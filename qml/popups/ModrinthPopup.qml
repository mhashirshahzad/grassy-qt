import "."
import "../components" 1.0
import "../theme" 1.0
import Grassy 1.0
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

CustomPopup {
    id: modrinthPopup

    property string serverFolder: ""
    property string errorMessage: ""

    ModrinthManager {
        id: modrinth
        serverFolder: modrinthPopup.serverFolder
    }

    errorState: errorMessage.length > 0
    width: Math.min(parent ? parent.width - 32 : 700, 700)
    height: Math.min(parent ? parent.height - 32 : 560, 560)

    ColumnLayout {
        anchors.fill: parent
        spacing: 10
        visible: modrinthPopup.opened

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: errorMessage.length > 0 ? errorMessage : "Mods & Plugins"
                font.pixelSize: 24
                font.bold: true
                color: errorMessage.length > 0 ? Theme.failureText : Theme.textBright
            }

            Label {
                text: "Browse Modrinth and install compatible mods and plugins directly into this server."
                color: Theme.subtext
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }

        // Filter row
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Label {
                    text: "Minecraft version"
                    color: Theme.subtext
                    font.pixelSize: 11
                }

                CustomTextField {
                    id: versionField
                    Layout.fillWidth: true
                    placeholderText: "e.g. 1.21.1"
                    onTextChanged: modrinth.setMinecraftVersion(text)
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Label {
                    text: "Loader"
                    color: Theme.subtext
                    font.pixelSize: 11
                }

                CustomTextField {
                    id: loaderField
                    Layout.fillWidth: true
                    placeholderText: "e.g. paper, fabric, forge"
                    onTextChanged: modrinth.setLoader(text)
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Label {
                    text: "Project type"
                    color: Theme.subtext
                    font.pixelSize: 11
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: modrinth.projectTypes

                        ThemedButton {
                            text: modelData
                            checkable: true
                            checked: modrinth.projectType === modelData.toLowerCase() ||
                                (modelData === "Any" && modrinth.projectType.length === 0)
                            buttonColor: checked ? Theme.accent : Theme.surface3
                            buttonTextColor: checked ? Theme.onAccent : Theme.text
                            onClicked: modrinth.setProjectType(modelData === "Any" ? "" : modelData)
                        }
                    }
                }
            }
        }

        // Search row
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    text: "Search"
                    color: Theme.subtext
                    font.pixelSize: 11
                }

                CustomTextField {
                    id: searchField
                    Layout.fillWidth: true
                    showSearchIcon: true
                    placeholderText: "Search Modrinth..."
                    onAccepted: {
                        if (!modrinth.searching && text.trim().length > 0)
                            modrinth.search(text);
                    }
                }
            }

            ThemedButton {
                text: modrinth.searching ? "Searching..." : "Search"
                enabled: !modrinth.searching && searchField.text.trim().length > 0
                onClicked: modrinth.search(searchField.text)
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

        RowLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignRight
            spacing: 8

            ThemedButton {
                text: "Close"
                onClicked: modrinthPopup.close()
            }

        }
    }

    Connections {
        target: modrinth
        function onInstalled(fileName) {
            errorMessage = "";
        }
    }
}
