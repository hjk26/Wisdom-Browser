#include "core.h"
#include "wisdom.h"
#include "shield.h"
namespace {
bool looksLikeUrl(const std::string& s) {
  if (s.find(' ') != std::string::npos) return false;
  if (s.find("://") != std::string::npos) return true;
  return s.find('.') != std::string::npos && s.find('.') + 1 < s.size();
}
}
Core::Core(QObject* p) : QObject(p) { W::S.load(); W::Sites.load(); W::Hist.load(); }
bool Core::setting(const QString& k) const { return W::S.on(k.toStdString()); }
void Core::setSetting(const QString& k, bool on) { W::S.set(k.toStdString(), on); }
QString Core::resolve(const QString& typed) const {
  std::string t = typed.trimmed().toStdString();
  if (t.empty()) return {};
  if (looksLikeUrl(t)) return QString::fromStdString(t.find("://") == std::string::npos ? "https://" + t : t);
  return QString::fromStdString(W::searchUrl(W::S.str("searchEngine"), t));
}
QString Core::host(const QString& u) const { return QString::fromStdString(W::hostOf(u.toStdString())); }
QString Core::clean(const QString& u) const { return QString::fromStdString(W::stripTrackingParams(u.toStdString())); }
void Core::visit(const QString& u, const QString& t) { W::Hist.visit(u.toStdString(), t.toStdString()); }
QVariantList Core::suggest(const QString& typed, int max) const {
  QVariantList out;
  for (auto* e : W::Hist.search(typed.toStdString(), (size_t)max))
    out.push_back(QVariantList{QString::fromStdString(e->title.empty() ? e->url : e->title), QString::fromStdString(e->url)});
  return out;
}
int Core::shieldDomains() const { return (int)W::shieldDomainCount(); }
QString Core::shieldRules() const { return QString::fromStdString(W::shieldRulesJson({}, true, "")); }
