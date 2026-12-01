import QtQuick
// Address pill: shows host muted until focused, then grows and becomes editable.
Item {
  id: a
  property string url: ""; property bool secure: true
  signal submitted(string text)
  height: 28
  readonly property bool editing: ti.activeFocus
  function focusAll() { ti.forceActiveFocus(); ti.selectAll() }
  Rectangle { id: bg; anchors.fill: parent; radius: Theme.radius + 1
    color: Theme.dark ? "white" : "black"; opacity: a.editing ? 0 : (m.containsMouse ? 0.08 : 0.05)
    Behavior on opacity { NumberAnimation { duration: Motion.fade } } }
  Rectangle { anchors.fill: parent; radius: Theme.radius + 1; color: Theme.ground; opacity: a.editing ? 1 : 0
    border.width: 1; border.color: Theme.dark ? "#3a3a3f" : "#dcdce2"; Behavior on opacity { NumberAnimation { duration: Motion.fade } } }
  Text { visible: !a.editing && ti.text.length > 0; anchors.centerIn: parent; text: (a.secure ? "🔒 " : "") + a.host(a.url)
    font.pixelSize: 12; font.family: Theme.family; font.weight: Font.Medium; color: Theme.ink; opacity: Theme.mutedOp + 0.1 }
  function host(u) { var m = /^[a-z]+:\/\/([^\/]+)/i.exec(u); return m ? m[1].replace(/^www\./, "") : u }
  TextInput { id: ti; anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; verticalAlignment: TextInput.AlignVCenter
    text: a.url; font.pixelSize: 12; font.family: Theme.family; color: Theme.ink; selectByMouse: true; clip: true
    opacity: a.editing ? 1 : 0; onAccepted: { a.submitted(text); focus = false }
    Keys.onEscapePressed: { text = a.url; focus = false } }
  MouseArea { id: m; anchors.fill: parent; hoverEnabled: true; enabled: !a.editing; onClicked: a.focusAll() }
  // Search-like "shake" on empty submit
  SequentialAnimation { id: shk
    NumberAnimation { target: a; property: "x"; to: a.x - 6; duration: 50 }
    NumberAnimation { target: a; property: "x"; to: a.x + 6; duration: 80 }
    NumberAnimation { target: a; property: "x"; to: a.x; duration: 50 } }
  function shake() { shk.restart() }
}
