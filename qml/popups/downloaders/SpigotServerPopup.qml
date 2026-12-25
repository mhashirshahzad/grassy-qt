import ".."
import "../../components" 1.0
import "../../theme" 1.0
import Grassy 1.0
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

CustomPopup {
    id: root

    property var modelObject
    property string minecraftVersion: ""
    property string statusMessage: ""
    property bool downloading: false
    property bool completed: false
    property var minecraftVersions: []
    property bool hasError: statusMessage.startsWith("Error")

    signal installationCompleted()

    function openFresh() {
        statusMessage = "Loading available versions...";
        downloading = false;
        completed = false;
        minecraftVersions = [];
        minecraftVersion = "";
        downloader.refreshSpigotVersions();
        root.open();
    }

    errorState: hasError
    successState: completed && !hasError
    width: Math.min(parent ? parent.width - 32 : 620, 620)
    height: content.implicitHeight + topPadding + bottomPadding

    ServerDownloader { id: downloader }

    Connections {
        target: downloader
        function onSpigotVersionsChanged(versions) {
            root.minecraftVersions = versions;
            root.minecraftVersion = versions.length > 0 ? versions[0] : "";
            root.statusMessage = "";
        }
        function onProgressChanged(progress) { progressBar.progressValue = progress; }
        function onCompleted(folderName) {
            root.downloading = false;
            root.completed = true;
            root.statusMessage = "BuildTools downloaded for " + folderName;
            if (root.modelObject)
                root.modelObject.refresh();
            root.installationCompleted();
        }
        function onFailed(message) {
            root.downloading = false;
            root.completed = false;
            root.statusMessage = "Error: " + message;
        }
    }

    ColumnLayout {
        id: content
        anchors.fill: parent
        spacing: 12

        Label {
            text: root.completed ? "BuildTools Downloaded!" : root.hasError ? root.statusMessage : "Add Spigot server"
            color: root.hasError ? Theme.failureText : root.completed ? Theme.accent : Theme.textBright
            font.pixelSize: 24
            font.bold: true
        }

        Label {
            visible: !root.hasError
            text: "Spigot uses BuildTools to compile the server for your selected Minecraft version."
            color: Theme.subtext
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Label {
            visible: !root.hasError
            text: "Start the server once after downloading; Grassy will run BuildTools.jar automatically."
            textFormat: Text.RichText
            color: Theme.warning
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Label {
            text: "Minecraft version"
            color: Theme.text
            Layout.fillWidth: true
        }

        ChoiceControl {
            Layout.fillWidth: true
            editable: true
            options: root.minecraftVersions
            currentIndex: Math.max(0, root.minecraftVersions.indexOf(root.minecraftVersion))
            editText: root.minecraftVersion
            onTextEdited: function(value) { root.minecraftVersion = value; }
            onActivated: function(value) { root.minecraftVersion = value; }
        }

        CustomLabeledProgressBar {
            id: progressBar
            property real progressValue: 0
            visible: root.downloading
            Layout.fillWidth: true
            label: "BuildTools download"
            standaloneActive: true
            currentValue: progressValue
            maximumValue: 1
            valueText: Math.round(progressValue * 100) + "%"
            progressStartColor: Theme.accent
            progressEndColor: Theme.accentHover
            labelColor: Theme.accent
            inactiveColor: Theme.surface3
        }

        Item { Layout.fillHeight: true }

        ThemedButton {
            Layout.fillWidth: true
            text: root.downloading ? "Downloading..." : "Download BuildTools"
            enabled: !root.downloading && root.minecraftVersion.length > 0
            onClicked: {
                root.statusMessage = "Downloading BuildTools...";
                root.downloading = true;
                root.completed = false;
                downloader.downloadSpigot(root.minecraftVersion);
            }
        }
    }
}
