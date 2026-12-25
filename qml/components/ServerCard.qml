import "../theme" 1.0
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: card

    required property string serverName
    required property string serverMotd
    required property string serverFolder
    property string serverMetadata: ""
    property string serverType: "Minecraft"
    property bool installRequired: false
    property var modelObject: null
    property bool serverRunning: false

    signal startClicked()
    signal editClicked()
    signal settingsClicked()
    signal folderClicked()
    signal contentClicked()
    signal deleteClicked()

    implicitHeight: content.implicitHeight + 24
    radius: Theme.radiusSmall
    color: cardHover.hovered ? Theme.surface2 : Theme.surface
    border.color: cardHover.hovered ? Theme.borderHover : Theme.border
    border.width: 1
    width: ListView.view ? ListView.view.width : 0

    Behavior on color { ColorAnimation { duration: 140 } }
    Behavior on border.color { ColorAnimation { duration: 140 } }

    HoverHandler { id: cardHover }

    ColumnLayout {
        id: content

        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        // Top row
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Label {
                text: card.serverName
                color: Theme.text
                font.pixelSize: 18
                Layout.fillWidth: true
            }

            IconButton {
                iconSource: "qrc:/icons/delete.svg"
                destructive: true
                ToolTip.text: "Delete Server"
                ToolTip.visible: hovered
                enabled: !card.serverRunning
                onClicked: card.deleteClicked()
            }

            IconButton {
                iconSource: "qrc:/icons/edit.svg"
                ToolTip.text: "Edit Server"
                ToolTip.visible: hovered
                enabled: !card.serverRunning
                onClicked: card.editClicked()
            }

            IconButton {
                iconSource: "qrc:/icons/folder.svg"
                ToolTip.text: "Open Server Folder"
                ToolTip.visible: hovered
                onClicked: card.folderClicked()
            }

            IconButton {
                iconSource: "qrc:/icons/plus.svg"
                ToolTip.text: "Mods and Plugins"
                ToolTip.visible: hovered
                onClicked: card.contentClicked()
            }

            IconButton {
                iconSource: "qrc:/icons/settings.svg"
                ToolTip.text: "Server Settings"
                ToolTip.visible: hovered
                onClicked: card.settingsClicked()
            }

        }

        Label {
            text: "Motd: " + card.serverMotd
            color: Theme.subtext
            elide: Text.ElideRight
            font.pixelSize: 14
            Layout.fillWidth: true
        }

        // Bottom row
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Label {
                text: "MetaData: " + card.serverMetadata
                color: Theme.subtext
                font.pixelSize: 11
                opacity: 0.7
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Item {
                width: 14
                height: 14

                // Breathing outer glow ring when server is active
                Rectangle {
                    anchors.centerIn: parent
                    width: 14
                    height: 14
                    radius: Theme.radiusPill > 0 ? width / 2 : 0
                    color: "transparent"
                    border.color: Theme.success
                    border.width: 1.5
                    visible: card.serverRunning

                    Behavior on radius { NumberAnimation { duration: 180 } }

                    SequentialAnimation on scale {
                        running: card.serverRunning
                        loops: Animation.Infinite
                        NumberAnimation { to: 1.4; duration: 900; easing.type: Easing.InOutQuad }
                        NumberAnimation { to: 0.9; duration: 900; easing.type: Easing.InOutQuad }
                    }
                    SequentialAnimation on opacity {
                        running: card.serverRunning
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.25; duration: 900; easing.type: Easing.InOutQuad }
                        NumberAnimation { to: 0.9; duration: 900; easing.type: Easing.InOutQuad }
                    }
                }

                Rectangle {
                    anchors.centerIn: parent
                    width: 8
                    height: 8
                    radius: Theme.radiusPill > 0 ? 4 : 0
                    color: card.serverRunning ? Theme.success : Theme.subtext2

                    Behavior on radius { NumberAnimation { duration: 180 } }
                    Behavior on color { ColorAnimation { duration: 200 } }
                }
            }

            ThemedButton {
                text: card.serverRunning ? "Running" : (card.installRequired ? "Install Server" : "Start Server")
                buttonColor: card.installRequired ? Theme.warning : card.serverRunning ? Theme.success : Theme.accent
                buttonHoverColor: card.installRequired ? Theme.warningHover : card.serverRunning ? Theme.successHover : Theme.accentHover
                buttonPressedColor: card.installRequired ? Theme.warningMuted : card.serverRunning ? Theme.successMuted : Theme.accentPressed
                onClicked: card.startClicked()
            }

        }

    }

}
