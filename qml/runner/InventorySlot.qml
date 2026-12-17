import "../theme" 1.0
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    id: root

    required property int slotNumber
    required property var stack

    color: Theme.surface1
    border.color: Theme.border
    border.width: 1

    Label {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 3
        text: root.slotNumber
        color: Theme.subtext2
        font.pixelSize: 9
    }

    Label {
        anchors.fill: parent
        anchors.margins: 4
        anchors.topMargin: 12
        anchors.bottomMargin: 12
        text: root.stack
              ? String(root.stack.id).replace(/^minecraft:/, "").replace(/_/g, " ")
              : ""
        color: Theme.text
        font.pixelSize: 10
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
    }

    Label {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 3
        text: root.stack && root.stack.Count > 1 ? String(root.stack.Count) : ""
        color: Theme.textBright
        font.pixelSize: 10
    }

    ToolTip.visible: slotMouse.containsMouse && root.stack !== null
    ToolTip.text: root.stack ? root.stack.id + " x" + root.stack.Count : ""

    MouseArea {
        id: slotMouse

        anchors.fill: parent
        hoverEnabled: true
    }
}
