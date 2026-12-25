import "../components" 1.0
import "../theme" 1.0
import Grassy 1.0
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: root

    property var runner: null

    color: Theme.surface0
    border.color: Theme.border
    radius: 0

    ModrinthManager {
        id: modrinth
        serverFolder: root.runner ? root.runner.serverFolder : ""
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    text: modrinth.loader === "paper" || modrinth.loader === "spigot" || modrinth.loader === "bukkit" || modrinth.loader === "purpur"
                          ? "Plugins"
                          : "Mods"
                    color: Theme.textBright
                    font.pixelSize: 20
                    font.bold: true
                }

                Label {
                    text: modrinth.minecraftVersion.length > 0
                          ? modrinth.minecraftVersion + (modrinth.loader.length > 0 ? " • " + modrinth.loader : "")
                          : "Compatible downloads"
                    color: Theme.subtext
                    font.pixelSize: 12
                }
            }

            ThemedButton {
                text: modrinth.searching ? "Searching..." : "Search"
                enabled: !modrinth.searching && searchField.text.trim().length > 0
                onClicked: modrinth.search(searchField.text)
            }
        }

        CustomTextField {
            id: searchField
            Layout.fillWidth: true
            showSearchIcon: true
            placeholderText: "Search Modrinth"
            onAccepted: {
                if (!modrinth.searching && text.trim().length > 0)
                    modrinth.search(text);
            }
        }

        Label {
            Layout.fillWidth: true
            text: modrinth.statusMessage
            visible: modrinth.statusMessage.length > 0
            color: modrinth.statusMessage.startsWith("Installed") ? Theme.successText :
                   modrinth.statusMessage.startsWith("Searching") ? Theme.subtext :
                   modrinth.statusMessage.startsWith("Downloading") ? Theme.accent :
                   modrinth.statusMessage.startsWith("No ") ? Theme.subtext : Theme.failureText
            wrapMode: Text.WordWrap
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            model: modrinth.projects

            delegate: Rectangle {
                required property var modelData
                width: ListView.view.width
                height: 82
                radius: Theme.radiusSmall
                color: mouseArea.containsMouse ? Theme.surface2 : Theme.surface1
                border.color: Theme.border

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 10

                    Rectangle {
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                        radius: Theme.radiusSmall
                        color: Theme.surface3
                        clip: true

                        Image {
                            anchors.fill: parent
                            anchors.margins: 4
                            source: modelData.iconUrl
                            fillMode: Image.PreserveAspectFit
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            text: modelData.title
                            color: Theme.textBright
                            font.bold: true
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Label {
                            text: modelData.description
                            color: Theme.subtext
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Label {
                            text: modelData.projectType + " • " + modelData.downloads.toLocaleString() + " downloads"
                            color: Theme.subtext2
                            font.pixelSize: 11
                        }
                    }

                    ThemedButton {
                        text: "Install"
                        onClicked: modrinth.installProject(modelData.id)
                    }
                }

                MouseArea {
                    id: mouseArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Qt.openUrlExternally("https://modrinth.com/" + modelData.projectType + "/" + modelData.slug)
                }
            }
        }
    }
}
