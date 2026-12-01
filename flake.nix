{
  description = "Gnosis — Epiphany with a Chromium engine";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  outputs = { self, nixpkgs }: let
    system = "x86_64-linux";
    pkgs = import nixpkgs { inherit system; config.allowUnfree = true; };
    nativeBrave = import ./engine/brave/native-ui.nix { inherit pkgs; };
    package = import ./package.nix { inherit pkgs; brave = nativeBrave; };
    # AppImage hosts have no /run/opengl-driver, so ship Mesa (Intel/AMD) in the bundle.
    appimageEntry = pkgs.writeShellScriptBin "gnosis" ''
      export LIBGL_DRIVERS_PATH=${pkgs.mesa}/lib/dri
      export GBM_BACKENDS_PATH=${pkgs.mesa}/lib/gbm
      export __EGL_VENDOR_LIBRARY_FILENAMES=${pkgs.mesa}/share/glvnd/egl_vendor.d/50_mesa.json
      export VK_DRIVER_FILES=${pkgs.mesa}/share/vulkan/icd.d/intel_icd.x86_64.json:${pkgs.mesa}/share/vulkan/icd.d/radeon_icd.x86_64.json
      for file in "$LIBGL_DRIVERS_PATH" "$GBM_BACKENDS_PATH" "$__EGL_VENDOR_LIBRARY_FILENAMES" ''${VK_DRIVER_FILES//:/ }; do
        test -e "$file" || { echo "Missing bundled graphics driver: $file" >&2; exit 1; }
      done
      # GTK graphics offload flickers (seen on KDE Wayland with Intel).
      export GDK_DISABLE="''${GDK_DISABLE-offload}"
      exec ${package}/bin/gnosis "$@"
    '';
    # Pinned: newer launchers mount the store wrongly on hosts without /nix.
    appimageBundler = builtins.getFlake "github:ralismark/nix-appimage/7946addbc0d97e358a6d7aefe5e82310f0fe6b18";
    # A chrooted process cannot create user namespaces, which Brave's sandbox
    # needs. Switch roots with pivot_root instead, as bubblewrap does.
    appimageApprun = pkgs.pkgsStatic.runCommandCC "AppRun" { } ''
      mkdir -p $out/mountroot
      cp ${appimageBundler}/appruns/userns-chroot/main.c main.c
      substituteInPlace main.c \
        --replace-fail '#include <sys/mount.h>' $'#include <sys/mount.h>\n#include <sys/syscall.h>' \
        --replace-fail '// tmpfs so we don' $'die_if(mount("none", "/", NULL, MS_REC | MS_SLAVE, NULL) < 0, "make / a slave mount");\n\t// tmpfs so we don' \
        --replace-fail 'die_if(chroot(mountroot) < 0, "cannot chroot %s", mountroot);' $'die_if(chdir(mountroot) < 0, "cannot enter %s", mountroot);\n\tdie_if(syscall(SYS_pivot_root, ".", ".") < 0, "cannot pivot_root %s", mountroot);\n\tdie_if(umount2(".", MNT_DETACH) < 0, "cannot detach old root");\n\tdie_if(chdir("/") < 0, "cannot enter new root");'
      $CC main.c -o $out/AppRun
    '';
    appimage = appimageBundler.inputs.nixpkgs.legacyPackages.${system}.pkgsStatic.callPackage "${appimageBundler}/mkAppImage.nix" {
      mkappimage-runtime = appimageBundler.packages.${system}.appimage-runtimes.appimage-type2-runtime;
      mkappimage-apprun = appimageApprun;
    } { program = "${appimageEntry}/bin/gnosis"; };
    compositorProbe = import ./engine/brave/compositor-probe.nix { inherit pkgs; };
    braveSeries = builtins.fromJSON (builtins.readFile ./engine/brave/patches/series.json);
    bravePatchChecker = pkgs.writeShellApplication {
      name = "check-brave-patches";
      runtimeInputs = [ pkgs.python3 pkgs.patch pkgs.cacert ];
      text = ''
        export SSL_CERT_FILE=${pkgs.cacert}/etc/ssl/certs/ca-bundle.crt
        if [ "$#" -eq 0 ]; then set -- --fetch; fi
        exec python3 ${./engine/tools/check-brave-patches.py} --patches ${./engine/brave/patches} "$@"
      '';
    };
    bravePatchInputs = pkgs.linkFarm "gnosis-brave-patch-inputs" ([ {
      name = "brave/package.json";
      path = pkgs.fetchurl {
        url = "https://raw.githubusercontent.com/brave/brave-core/v${braveSeries.brave_version}/package.json";
        sha256 = braveSeries.metadata_sha256;
      };
    } ] ++ pkgs.lib.mapAttrsToList (name: sha256: {
      inherit name;
      path = pkgs.fetchurl {
        url = "https://raw.githubusercontent.com/chromium/chromium/${braveSeries.chromium_version}/${name}";
        inherit sha256;
      };
    }) braveSeries.sources);
  in {
    packages.${system} = { default = package; appimage = appimage; gnosis = package; compositor-probe = compositorProbe; cef-sdk = package.cefSdk; brave-native-ui = nativeBrave; };
    apps.${system} = {
      default = { type = "app"; program = "${package}/bin/gnosis"; };
      mcp = { type = "app"; program = "${package}/bin/gnosis-mcp"; };
      compositor-probe = { type = "app"; program = "${compositorProbe}/bin/gnosis-compositor-probe"; };
      check-brave-patches = { type = "app"; program = "${bravePatchChecker}/bin/check-brave-patches"; };
    };
    checks.${system} = {
      rebrand = package.rebrandCheck;
      brave-patches = assert pkgs.lib.assertMsg
        (pkgs.brave.version == braveSeries.brave_version)
        "Brave version drift: run check-brave-patches --fetch --brave-version <new-version> --upgrade and review the pin.";
        pkgs.runCommand "gnosis-brave-patches" { nativeBuildInputs = [ pkgs.python3 pkgs.patch ]; } ''
          python3 ${./engine/tools/check-brave-patches.py} ${bravePatchInputs} \
            --patches ${./engine/brave/patches} --report "$out"
        '';
    };
    devShells.${system}.default = pkgs.mkShell {
      inputsFrom = [ package ];
      packages = with pkgs; [ cmake ninja meson pkg-config python3 nodejs xorg-server imagemagick gdb xdotool ];
      CEF_ROOT = package.cefSdk;
      UBLOCK_DIR = package.ublock;
      KEEPASSXC_DIR = package.keepassxcBrowser;
      LD_LIBRARY_PATH = pkgs.lib.makeLibraryPath package.cefSdk.buildInputs;
    };
  };
}
