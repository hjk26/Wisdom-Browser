import QtQuick
// Downloads popover with spring-in and per-item progress bars.
Item {
  id: d
  property bool open: false
  property var items: []            // [{name, progress 0..1}]
  width: 280; height: 16 + Math.max(1, items.length) * 44
  visible: opacity > 0.01; opacity: open ? 1 : 0; scale: open ? 1 : 0.96; transformOrigin: Item.TopRight
  Behavior on opacity { NumberAnimation { duration: Motion.fade } }
  Behavior on scale { SpringAnimation { spring: Motion.peek.spring; damping: 0.55; epsilon: 0.001 } }
  Rectangle { anchors.fill: parent; anchors.topMargin: 6; radius: 15; color: "black"; opacity: .12 }
  Rectangle { anchors.fill: parent; radius: 14; color: Theme.dark ? "#26262a" : "#fbfbfd"; border.color: "#14000000" }
  Text { visible: d.items.length === 0; anchors.centerIn: parent; text: "No downloads yet"; font.pixelSize: 12; color: Theme.ink; opacity: .45 }
  Column { x: 8; y: 8; width: parent.width - 16
    Repeater { model: d.items
      Item { width: parent.width; height: 44
        Text { x: 10; y: 6; text: modelData.name; font.pixelSize: 12; font.family: Theme.family; color: Theme.ink; width: parent.width - 20; elide: Text.ElideMiddle }
        Rectangle { x: 10; y: 28; width: parent.width - 20; height: 4; radius: 2; color: Theme.wash; opacity: .08 }
        Rectangle { x: 10; y: 28; height: 4; radius: 2; color: "#4f7cff"; width: (parent.width - 20) * modelData.progress
          Behavior on width { NumberAnimation { duration: 200; easing.type: Easing.OutQuad } } } } } }
}
