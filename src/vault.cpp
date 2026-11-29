#include "vault.h"
#include <libsecret/secret.h>
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"

namespace W {

static const SecretSchema* schema() {
  static const SecretSchema s = {
    "app.wisdom.Browser.Password", SECRET_SCHEMA_NONE,
    {{"origin", SECRET_SCHEMA_ATTRIBUTE_STRING}, {"username", SECRET_SCHEMA_ATTRIBUTE_STRING}, {"NULL", SECRET_SCHEMA_ATTRIBUTE_STRING}}};
  return &s;
}

bool vaultAvailable() {
  GError* e = nullptr;
  SecretService* svc = secret_service_get_sync(SECRET_SERVICE_NONE, nullptr, &e);
  if (e) g_error_free(e);
  if (!svc) return false;
  g_object_unref(svc); return true;
}

bool vaultSave(const std::string& origin, const std::string& user, const std::string& pass) {
  GError* e = nullptr;
  std::string label = "Wisdom: " + user + " @ " + origin;
  bool ok = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, label.c_str(), pass.c_str(), nullptr, &e,
                                       "origin", origin.c_str(), "username", user.c_str(), nullptr);
  if (e) g_error_free(e);
  return ok;
}

static std::vector<Cred> search(const std::string* origin, bool secrets) {
  std::vector<Cred> out;
  GError* e = nullptr;
  GHashTable* attrs = g_hash_table_new(g_str_hash, g_str_equal);
  if (origin) g_hash_table_insert(attrs, (gpointer) "origin", (gpointer)origin->c_str());
  int flags = SECRET_SEARCH_ALL | SECRET_SEARCH_UNLOCK | (secrets ? SECRET_SEARCH_LOAD_SECRETS : 0);
  GList* items = secret_password_searchv_sync(schema(), attrs, (SecretSearchFlags)flags, nullptr, &e);
  g_hash_table_unref(attrs);
  if (e) g_error_free(e);
  for (GList* l = items; l; l = l->next) {
    SecretRetrievable* r = SECRET_RETRIEVABLE(l->data);
    GHashTable* a = secret_retrievable_get_attributes(r);
    const char* o = (const char*)g_hash_table_lookup(a, "origin");
    const char* u = (const char*)g_hash_table_lookup(a, "username");
    Cred c; c.origin = o ? o : ""; c.user = u ? u : "";
    if (secrets) {
      SecretValue* v = secret_retrievable_retrieve_secret_sync(r, nullptr, nullptr);
      if (v) { const char* t = secret_value_get_text(v); if (t) c.pass = t; secret_value_unref(v); }
    }
    g_hash_table_unref(a);
    out.push_back(c);
  }
  g_list_free_full(items, g_object_unref);
  return out;
}

std::vector<Cred> vaultFor(const std::string& origin) { return search(&origin, true); }
std::vector<Cred> vaultAll() { return search(nullptr, false); }

std::string vaultPassword(const std::string& origin, const std::string& user) {
  GError* e = nullptr;
  gchar* p = secret_password_lookup_sync(schema(), nullptr, &e, "origin", origin.c_str(), "username", user.c_str(), nullptr);
  if (e) g_error_free(e);
  std::string r = p ? p : "";
  if (p) secret_password_free(p);
  return r;
}

void vaultRemove(const std::string& origin, const std::string& user) {
  GError* e = nullptr;
  secret_password_clear_sync(schema(), nullptr, &e, "origin", origin.c_str(), "username", user.c_str(), nullptr);
  if (e) g_error_free(e);
}

}  // namespace W
