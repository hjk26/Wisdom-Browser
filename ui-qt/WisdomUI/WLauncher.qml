import QtQuick
// Command-palette style launcher (radius 14), springs in with a dim scrim.
Item {
  id: l
  property bool open: false
  property var results: []
  property int sel: -1
  onResultsChanged: sel = -1
  signal chosen(string text)
  signal queryChanged(string text)
  anchors.fill: parent; visible: opacity > 0.01; opacity: open ? 1 : 0
  Behavior on opacity { NumberAnimation { duration: Motion.fade } }
  onOpenChanged: if (open) { ti.text = ""; ti.forceActiveFocus() }
  Rectangle { anchors.fill: parent; color: "black"; opacity: 0.18 }
  MouseArea { anchors.fill: parent; onClicked: l.open = false }
  Item { id: card; width: 520; height: 52 + list.height; anchors.horizontalCenter: parent.horizontalCenter; y: 110
    scale: l.open ? 1 : 0.96; transformOrigin: Item.Top
    Behavior on scale { SpringAnimation { spring: Motion.peek.spring; damping: 0.55; epsilon: 0.001 } }
    Rectangle { anchors.fill: parent; anchors.topMargin: 8; radius: Theme.launcherRadius + 2; color: "black"; opacity: 0.14 }
    Rectangle { anchors.fill: parent; radius: Theme.launcherRadius; color: Theme.dark ? "#26262a" : "#fbfbfd"; border.color: "#14000000" }
    TextInput { id: ti; x: 18; width: parent.width - 36; height: 52; verticalAlignment: TextInput.AlignVCenter
      font.pixelSize: 16; font.family: Theme.family; color: Theme.ink; clip: true
      onTextChanged: l.queryChanged(text)
      onAccepted: { l.chosen(l.results.length && l.sel >= 0 ? l.results[l.sel][2] : text); l.open = false }
      Keys.onDownPressed: l.sel = Math.min(l.results.length - 1, l.sel + 1)
      Keys.onUpPressed: l.sel = Math.max(-1, l.sel - 1)
      Keys.onEscapePressed: l.open = false
      Text { visible: !ti.text; anchors.verticalCenter: parent.verticalCenter; text: "Search or enter address"; font: ti.font; color: Theme.ink; opacity: 0.35 } }
    Column { id: list; y: 52; x: 8; width: parent.width - 16; height: l.results.length ? l.results.length * Theme.rowHRoomy + 8 : 0
      Behavior on height { NumberAnimation { duration: 140; easing.type: Easing.OutQuad } }
      Repeater { model: l.results; WRow { width: list.width; height: Theme.rowHRoomy; text: modelData[0]; trailing: modelData[1]; selected: index === l.sel
        onClicked: { l.chosen(modelData[2]); l.open = false } } } }
  }
}
