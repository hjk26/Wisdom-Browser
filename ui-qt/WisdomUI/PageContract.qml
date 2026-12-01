import QtQuick
// The interface the UI expects from ANY web view backend (placeholder now, WPE later).
// A backend item must provide these; Main.qml only talks to this.
Item {
  property string url: ""; property string title: ""
  property bool loading: false; property real progress: 0
  property bool canGoBack: false; property bool canGoForward: false
  signal downloadStarted(string name)
  function load(u) { url = u; title = u }
  function goBack() {} function goForward() {} function reload() {} function stop() {}
}
