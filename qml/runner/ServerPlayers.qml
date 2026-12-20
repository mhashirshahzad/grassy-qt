import "../components"
import "../theme" 1.0
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: root

    property var runner: null
    property string searchText: ""
    property string selectedUuid: ""
    readonly property var visiblePlayers: {
        const players = runner && runner.players ? runner.players : [];
        const query = searchText.trim().toLocaleLowerCase();
        return players.filter(function(player) {
            return query.length === 0 || player.name.toLocaleLowerCase().indexOf(query) >= 0;
        });
    }
    readonly property var selectedPlayer: {
        for (let index = 0; index < visiblePlayers.length; ++index) {
            if (visiblePlayers[index].uuid === selectedUuid)
                return visiblePlayers[index];
        }
        return visiblePlayers.length > 0 ? visiblePlayers[0] : null;
    }

    function inventoryItemAt(slot) {
        const inventory = selectedPlayer && selectedPlayer.inventory ? selectedPlayer.inventory : [];
        for (let index = 0; index < inventory.length; ++index) {
            if (inventory[index].Slot === slot)
                return inventory[index];
        }
        return null;
    }

    color: Theme.surface0
    border.color: Theme.border
    radius: 0

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Label {
                text: "Players"
                color: Theme.text
                font.pixelSize: 18
                Layout.fillWidth: true
            }

            Label {
                text: {
                    const players = root.runner && root.runner.players ? root.runner.players : [];
                    const online = players.filter(function(player) { return player.online; }).length;
                    return online + " online / " + players.length + " known";
                }
                color: Theme.subtext
                font.pixelSize: 12
            }

            IconButton {
                iconSource: "qrc:/icons/refresh.svg"
                ToolTip.visible: hovered
                ToolTip.text: "Refresh players"
                enabled: root.runner !== null
                onClicked: root.runner.refreshPlayers()
            }
        }

        CustomTextField {
            Layout.fillWidth: true
            placeholderText: "Search players..."
            showSearchIcon: true
            onTextChanged: root.searchText = text
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                Layout.preferredWidth: 230
                Layout.minimumWidth: 180
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: root.visiblePlayers

                delegate: PlayerCard {
                    required property var modelData
                    width: ListView.view.width
                    playerName: modelData.name
                    playerOnline: modelData.online
                    selected: root.selectedPlayer ? modelData.uuid === root.selectedPlayer.uuid : false
                    onClicked: root.selectedUuid = modelData.uuid
                }

                Label {
                    anchors.centerIn: parent
                    visible: root.visiblePlayers.length === 0
                    text: root.searchText.trim().length > 0
                          ? "No matching players"
                          : "Players will appear here as they join"
                    color: Theme.subtext
                }
            }

            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                color: Theme.border
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 10

                Label {
                    Layout.fillWidth: true
                    text: root.selectedPlayer
                          ? "Inventory - " + root.selectedPlayer.name
                          : "Inventory"
                    color: Theme.text
                    font.pixelSize: 16
                    elide: Text.ElideRight
                }

                GridView {
                    id: mainInventoryGrid

                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.floor(width / 9) * 3
                    cellWidth: width / 9
                    cellHeight: cellWidth
                    interactive: false
                    model: 27

                    delegate: InventorySlot {
                        required property int index
                        width: mainInventoryGrid.cellWidth - 4
                        height: mainInventoryGrid.cellHeight - 4
                        slotNumber: index + 9
                        stack: root.inventoryItemAt(index + 9)
                    }

                    Label {
                        anchors.centerIn: parent
                        visible: !root.selectedPlayer ||
                                 !root.selectedPlayer.inventory ||
                                 root.selectedPlayer.inventory.length === 0
                        text: root.selectedPlayer
                              ? "No saved inventory data"
                              : "Select a player to view inventory"
                        color: Theme.subtext
                        z: 1
                    }
                }

                GridView {
                    id: hotbarGrid

                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    Layout.preferredHeight: Math.floor(width / 9)
                    cellWidth: width / 9
                    cellHeight: cellWidth
                    interactive: false
                    model: 9

                    delegate: InventorySlot {
                        required property int index
                        width: hotbarGrid.cellWidth - 4
                        height: hotbarGrid.cellHeight - 4
                        slotNumber: index
                        stack: root.inventoryItemAt(index)
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: "Player inventory slots"
                    color: Theme.subtext2
                    font.pixelSize: 11
                }

                Item {
                    Layout.fillHeight: true
                }
            }
        }
    }
}
