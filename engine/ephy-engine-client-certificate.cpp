/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ephy-engine-client-certificate.h"
#include "ephy-engine-session.h"
#include <string>
#include <vector>

namespace {
struct Candidate {
  std::string subject, issuer;
  GTlsCertificate *certificate = nullptr;
};
struct ClientCertificate {
  std::string host;
  int port = 0;
  bool proxy = false, resolved = false;
  EphyEngineSession *session = nullptr;
  GCancellable *cancellable = g_cancellable_new();
  std::vector<Candidate> candidates;
  ~ClientCertificate() {
    for (auto &candidate : candidates) g_clear_object(&candidate.certificate);
    g_clear_object(&cancellable);
    g_clear_object(&session);
  }
};
}

struct _EphyEngineClientCertificate { GObject parent; ClientCertificate *data; };
G_DEFINE_TYPE(EphyEngineClientCertificate, ephy_engine_client_certificate, G_TYPE_OBJECT)

static void ephy_engine_client_certificate_class_init(EphyEngineClientCertificateClass *klass) {
  G_OBJECT_CLASS(klass)->finalize = +[](GObject *object) {
    auto *data = EPHY_ENGINE_CLIENT_CERTIFICATE(object)->data;
    data->resolved = true;
    g_cancellable_cancel(data->cancellable);
    delete data;
    G_OBJECT_CLASS(ephy_engine_client_certificate_parent_class)->finalize(object);
  };
  g_signal_new("finished", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST, 0,
    nullptr, nullptr, nullptr, G_TYPE_NONE, 0);
}

static void ephy_engine_client_certificate_init(EphyEngineClientCertificate *self) {
  self->data = new ClientCertificate;
}

const char *ephy_engine_client_certificate_get_host(EphyEngineClientCertificate *self) { return self->data->host.c_str(); }
gint ephy_engine_client_certificate_get_port(EphyEngineClientCertificate *self) { return self->data->port; }
gboolean ephy_engine_client_certificate_is_proxy(EphyEngineClientCertificate *self) { return self->data->proxy; }
gboolean ephy_engine_client_certificate_is_ephemeral(EphyEngineClientCertificate *self) { return ephy_engine_session_is_ephemeral(self->data->session); }
gboolean ephy_engine_client_certificate_is_resolved(EphyEngineClientCertificate *self) { return self->data->resolved; }
guint ephy_engine_client_certificate_get_n_certificates(EphyEngineClientCertificate *self) { return self->data->candidates.size(); }
const char *ephy_engine_client_certificate_get_subject(EphyEngineClientCertificate *self, guint index) {
  return index < self->data->candidates.size() ? self->data->candidates[index].subject.c_str() : nullptr;
}
const char *ephy_engine_client_certificate_get_issuer(EphyEngineClientCertificate *self, guint index) {
  return index < self->data->candidates.size() ? self->data->candidates[index].issuer.c_str() : nullptr;
}
GTlsCertificate *ephy_engine_client_certificate_get_certificate(EphyEngineClientCertificate *self, guint index) {
  return index < self->data->candidates.size() ? self->data->candidates[index].certificate : nullptr;
}
GCancellable *ephy_engine_client_certificate_get_cancellable(EphyEngineClientCertificate *self) { return self->data->cancellable; }

gboolean ephy_engine_client_certificate_select(EphyEngineClientCertificate *self, guint index) {
  g_return_val_if_fail(EPHY_IS_ENGINE_CLIENT_CERTIFICATE(self), false);
  // No candidate carries a handle the Brave backend can accept, so a selection never resolves.
  (void) index;
  return false;
}
gboolean ephy_engine_client_certificate_cancel(EphyEngineClientCertificate *self) {
  g_return_val_if_fail(EPHY_IS_ENGINE_CLIENT_CERTIFICATE(self), false);
  auto *data = self->data;
  if (data->resolved) return false;
  g_autoptr(EphyEngineClientCertificate) keep_alive = EPHY_ENGINE_CLIENT_CERTIFICATE(g_object_ref(self));
  data->resolved = true;
  g_cancellable_cancel(data->cancellable);
  g_signal_emit_by_name(self, "finished");
  return true;
}
