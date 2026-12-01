#include "core.h"
#include "wisdom.h"
#include "shield.h"
#include <QSet>
namespace {
bool looksLikeUrl(const std::string& s) {
  if (s.find(' ') != std::string::npos) return false;
  if (s.find("://") != std::string::npos) return true;
  return s.find('.') != std::string::npos && s.find('.') + 1 < s.size();
}
}
Core::Core(QObject* p) : QObject(p) { W::S.load(); W::Sites.load(); W::Hist.load(); W::BM.load(); }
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
  QVariantList out; std::string q = typed.toLower().toStdString(); QSet<QString> seen;
  auto add = [&](const std::string& title, const std::string& url, const char* kind) {
    QString u = QString::fromStdString(url); if (seen.contains(u) || out.size() >= max) return; seen.insert(u);
    out.push_back(QVariantList{QString::fromStdString(title.empty() ? url : title), kind, u}); };
  if (!q.empty()) for (auto& b : W::BM.items) {
    std::string t = b.title, u = b.url; for (auto& ch : t) ch = tolower(ch); for (auto& ch : u) ch = tolower(ch);
    if (t.find(q) != std::string::npos || u.find(q) != std::string::npos) add(b.title, b.url, "bookmark"); }
  for (auto* e : W::Hist.search(q, (size_t)max)) add(e->title, e->url, "history");
  return out;
}
bool Core::isBookmarked(const QString& u) const { return W::BM.find(u.toStdString()) != nullptr; }
void Core::toggleBookmark(const QString& u, const QString& t) {
  if (W::BM.find(u.toStdString())) W::BM.removeUrl(u.toStdString()); else W::BM.add(t.toStdString(), u.toStdString());
  W::BM.save(); emit bookmarksChanged(); }
QString Core::complete(const QString& t) const { return QString::fromStdString(W::Hist.complete(t.toStdString())); }
int Core::shieldDomains() const { return (int)W::shieldDomainCount(); }
QString Core::shieldRules() const { return QString::fromStdString(W::shieldRulesJson({}, true, "")); }
