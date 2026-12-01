#pragma once
#include <QObject>
#include <QVariantList>
#include <QString>
// Bridge from QML to Wisdom's existing (GTK-free) logic: settings, bookmarks, history, search, shield.
class Core : public QObject {
  Q_OBJECT
signals:
  void bookmarksChanged();
public:
  explicit Core(QObject* parent = nullptr);
  Q_INVOKABLE bool setting(const QString& key) const;
  Q_INVOKABLE void setSetting(const QString& key, bool on);
  Q_INVOKABLE QString resolve(const QString& typed) const;      // URL or search URL
  Q_INVOKABLE QString host(const QString& url) const;
  Q_INVOKABLE QString clean(const QString& url) const;           // strips tracking params
  Q_INVOKABLE void visit(const QString& url, const QString& title);
  Q_INVOKABLE QVariantList suggest(const QString& typed, int max = 6) const;  // [[title,url],...]
  Q_INVOKABLE bool isBookmarked(const QString& url) const;
  Q_INVOKABLE void toggleBookmark(const QString& url, const QString& title);
  Q_INVOKABLE QString complete(const QString& typed) const;      // inline prediction
  Q_INVOKABLE int shieldDomains() const;
  Q_INVOKABLE QString shieldRules() const;                       // content-blocker JSON for the engine
};
