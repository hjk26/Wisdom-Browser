import QtQuick
// Settings-style sheet: toggle rows grouped in a card.
Item {
  id: sh
  property bool open: false
  property var rows: []              // [{key, label, hint, on}]
  signal changed(string key, bool value)
  anchors.fill: parent; visible: opacity > 0.01; opacity: open ? 1 : 0
  Behavior on opacity { NumberAnimation { duration: Motion.fade } }
  Rectangle { anchors.fill: parent; color: "black"; opacity: 0.18 }
  MouseArea { anchors.fill: parent; onClicked: sh.open = false }
  Item { id: card; width: 440; height: col.height + 68; anchors.centerIn: parent
    scale: sh.open ? 1 : 0.96; Behavior on scale { SpringAnimation { spring: Motion.peek.spring; damping: 0.55; epsilon: 0.001 } }
    Rectangle { anchors.fill: parent; anchors.topMargin: 8; radius: 18; color: "black"; opacity: .14 }
    Rectangle { anchors.fill: parent; radius: 16; color: Theme.dark ? "#26262a" : "#fbfbfd"; border.color: "#14000000" }
    Text { id: hdr; x: 22; y: 18; text: "Settings"; font.pixelSize: 15; font.weight: Font.DemiBold; font.family: Theme.family; color: Theme.ink; height: 22 }
    Column { id: col; x: 12; y: 54; width: parent.width - 24
      Repeater { model: sh.rows
        Item { width: parent.width; height: 48
          Text { x: 10; y: 7; text: modelData.label; font.pixelSize: 13; font.family: Theme.family; color: Theme.ink }
          Text { x: 10; y: 26; text: modelData.hint; font.pixelSize: 11; font.family: Theme.family; color: Theme.ink; opacity: .5 }
          WToggle { anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter; on: modelData.on
            onToggled: (v) => sh.changed(modelData.key, v) } } } }
  }
}
