import "../components"
import "../theme" 1.0
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

FocusScope {
    id: root

    property var runner: null
    property color borderColor: Theme.border
    property int searchIndex: -1
    property var searchMatches: []
    property string renderedHtml: ""
    property bool updatingSearch: false
    property int completionIndex: -1
    property string requestedCompletionText: ""
    property bool completionCycleActive: false
    property string completionCycleBaseLine: ""
    property int completionCycleBaseCursor: -1
    property int completionCycleTokenStart: -1
    property var completionCycleCandidates: []
    property int completionCycleIndex: -1
    property bool applyingCompletionCycle: false

    function updateSearch() {
        var html = root.runner ? root.runner.consoleHtml : "error: runner is null";
        var query = searchBar.query ? searchBar.query.trim() : "";

        if (query.length === 0) {
            root.searchMatches = [];
            root.searchIndex = -1;
            root.updatingSearch = true;
            root.renderedHtml = html;
            root.updatingSearch = false;
            return;
        }

        var source = root.runner ? root.runner.consoleText : "";
        var normalizedSource = source.toLocaleLowerCase();
        var normalizedQuery = query.toLocaleLowerCase();
        var matches = [];

        var offset = 0;
        while ((offset = normalizedSource.indexOf(normalizedQuery, offset)) >= 0) {
            matches.push(offset);
            offset += normalizedQuery.length;
        }

        root.searchMatches = matches;
        root.searchIndex = matches.length > 0 ? matches[0] : -1;
        if (matches.length > 0)
            html = root.highlightMatches(html, matches, query.length);

        root.updatingSearch = true;
        root.renderedHtml = html;
        root.updatingSearch = false;
    }

    function highlightMatches(html, matches, matchLength) {
        var result = "";
        var plainIndex = 0;
        var matchNumber = 0;
        var index = 0;

        while (index < html.length) {
            if (html[index] === "<") {
                var tagEnd = html.indexOf(">", index);
                if (tagEnd < 0) {
                    result += html.slice(index);
                    break;
                }
                var tag = html.slice(index, tagEnd + 1);
                result += tag;
                if (tag.toLowerCase().indexOf("<br") === 0)
                    plainIndex++;
                index = tagEnd + 1;
                continue;
            }

            var unitEnd = html[index] === "&" ? html.indexOf(";", index) + 1 : index + 1;
            if (unitEnd <= index)
                unitEnd = index + 1;

            if (matchNumber < matches.length && plainIndex === matches[matchNumber])
                result += "<span style=\"background-color: " + Theme.selection + ";\">";

            result += html.slice(index, unitEnd);
            plainIndex++;
            index = unitEnd;

            if (matchNumber < matches.length && plainIndex === matches[matchNumber] + matchLength) {
                result += "</span>";
                matchNumber++;
            }
        }

        return result;
    }

    function openSearch() {
        if (searchBar.shown) {
            closeSearch();
            return;
        }

        searchBar.showSearch();
    }

    function closeSearch() {
        searchBar.hideSearch();
        outputText.deselect();
        root.updateSearch();
        commandInput.forceActiveFocus();
    }

    function requestCommandCompletions() {
        if (root.runner && root.runner.running && root.runner.completionBridgeReady) {
            root.requestedCompletionText = commandInput.text.slice(0, commandInput.cursorPosition);
            root.runner.requestCommandCompletions(root.requestedCompletionText);
        }
    }

    function resetCompletionCycle() {
        root.completionCycleActive = false;
        root.completionCycleBaseLine = "";
        root.completionCycleBaseCursor = -1;
        root.completionCycleTokenStart = -1;
        root.completionCycleCandidates = [];
        root.completionCycleIndex = -1;
    }

    function cycleCommandCompletion(direction) {
        if (!root.runner || !root.runner.commandCompletions.length)
            return;

        if (!root.completionCycleActive) {
            var candidates = root.runner.commandCompletions.slice();
            if (candidates.length === 0)
                return;

            root.completionCycleBaseLine = commandInput.text;
            root.completionCycleBaseCursor = commandInput.cursorPosition;
            var beforeCursor = root.completionCycleBaseLine.slice(0, root.completionCycleBaseCursor);
            root.completionCycleTokenStart =
                Math.max(beforeCursor.lastIndexOf(" "), beforeCursor.lastIndexOf("\t")) + 1;
            root.completionCycleCandidates = candidates;
            root.completionCycleActive = true;
            root.completionCycleIndex = root.completionIndex >= 0
                ? root.completionIndex : direction > 0 ? 0 : candidates.length - 1;
        } else {
            var candidateCount = root.completionCycleCandidates.length;
            root.completionCycleIndex =
                (root.completionCycleIndex + direction + candidateCount) % candidateCount;
        }

        var suggestion = String(root.completionCycleCandidates[root.completionCycleIndex]);
        var prefix = root.completionCycleBaseLine.slice(0, root.completionCycleTokenStart);
        var suffix = root.completionCycleBaseLine.slice(root.completionCycleBaseCursor);
        root.applyingCompletionCycle = true;
        commandInput.text = prefix + suggestion + suffix;
        commandInput.cursorPosition = prefix.length + suggestion.length;
        root.applyingCompletionCycle = false;
        root.completionIndex = root.completionCycleIndex;
        root.requestedCompletionText =
            root.completionCycleBaseLine.slice(0, root.completionCycleBaseCursor);
        completionPopup.open();
        commandInput.forceActiveFocus();
    }

    function applyCommandCompletion(suggestion) {
        var line = commandInput.text;
        var cursor = commandInput.cursorPosition;
        var beforeCursor = line.slice(0, cursor);
        var tokenStart = Math.max(beforeCursor.lastIndexOf(" "), beforeCursor.lastIndexOf("\t")) + 1;
        var replacement = String(suggestion);
        root.resetCompletionCycle();
        commandInput.text = beforeCursor.slice(0, tokenStart) + replacement + line.slice(cursor);
        commandInput.cursorPosition = tokenStart + replacement.length;
        root.completionIndex = -1;
        completionPopup.close();
        commandInput.forceActiveFocus();
    }

    function scrollToMatch(position) {
        var matchRect = outputText.positionToRectangle(position);
        var topInset = 12;
        var bottomInset = outputScroll.height - 12;
        var maximumContentY = Math.max(0, outputScroll.contentHeight - outputScroll.height);
        var targetContentY = outputScroll.contentY;

        if (matchRect.y < targetContentY + topInset)
            targetContentY = matchRect.y - topInset;
        else if (matchRect.y + matchRect.height > targetContentY + bottomInset)
            targetContentY = matchRect.y + matchRect.height - bottomInset;

        outputScroll.contentY = Math.max(0, Math.min(maximumContentY, targetContentY));
    }

    function findMatch(backward) {
        if (root.searchMatches.length === 0) {
            root.searchIndex = -1;
            outputText.deselect();
            return;
        }

        var current = root.searchMatches.indexOf(root.searchIndex);
        var next = (current + (backward ? -1 : 1) + root.searchMatches.length) % root.searchMatches.length;
        root.searchIndex = root.searchMatches[next];
        outputText.select(root.searchIndex, root.searchIndex + searchBar.query.length);
        var selectedPosition = root.searchIndex;
        Qt.callLater(function() {
            root.scrollToMatch(selectedPosition);
        });
    }

    function scrollToBottom() {
        outputScroll.contentY = Math.max(0, outputScroll.contentHeight - outputScroll.height);
    }

    Shortcut {
        sequence: "Ctrl+F"
        context: Qt.WindowShortcut
        onActivated: root.openSearch()
    }

    Component.onCompleted: {
        root.updateSearch();
        commandInput.forceActiveFocus();
    }

    onRunnerChanged: root.updateSearch()

    Connections {
        target: root.runner
        function onConsoleHtmlChanged() {
            root.updateSearch();
        }
        function onCommandCompletionsChanged() {
            root.resetCompletionCycle();
            root.completionIndex = -1;
            if (root.runner && root.runner.completionBridgeReady &&
                    root.runner.commandCompletions.length > 0 && commandInput.activeFocus &&
                    root.requestedCompletionText ===
                    commandInput.text.slice(0, commandInput.cursorPosition))
                completionPopup.open();
            else
                completionPopup.close();
        }
        function onCompletionBridgeReadyChanged() {
            if (root.runner && root.runner.completionBridgeReady && commandInput.text.length > 0)
                completionDebounce.restart();
            else
                completionPopup.close();
        }
    }

    Timer {
        id: completionDebounce
        interval: 140
        repeat: false
        onTriggered: root.requestCommandCompletions()
    }

    Rectangle {
        id: terminalFrame

        anchors.fill: parent
        color: Theme.surface0
        border.color: root.borderColor
        radius: 0

        Flickable {
            id: outputScroll

            anchors.fill: parent
            anchors.margins: 12
            anchors.bottomMargin: commandBar.height + 24
            contentWidth: width
            contentHeight: outputText.implicitHeight
            clip: true
            onContentHeightChanged: Qt.callLater(root.scrollToBottom)

            TextEdit {
                id: outputText

                width: outputScroll.width
                readOnly: true
                text: root.renderedHtml
                textFormat: TextEdit.RichText
                color: Theme.text
                font.family: Theme.monoFamily
                font.pixelSize: 13
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                onTextChanged: {
                    if (!root.updatingSearch)
                        Qt.callLater(root.scrollToBottom);
                }
            }

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }

        }

        SearchBar {
            id: searchBar

            anchors.bottom: commandBar.top
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.bottomMargin: 8
            width: 360
            height: 40
            z: 2

            currentMatch: root.searchMatches.indexOf(root.searchIndex)
            matchCount: root.searchMatches.length
            onQueryChanged: {
                root.updateSearch();
                root.searchIndex = -1;
                if (root.searchMatches.length > 0)
                    Qt.callLater(function() {
                        root.findMatch(false);
                    });
            }
            onCloseClicked: root.closeSearch()
            onPreviousClicked: root.findMatch(true)
            onNextClicked: root.findMatch(false)
            onSearchSubmitted: function(backward) {
                root.findMatch(backward);
            }

        }

        Popup {
            id: completionPopup

            parent: terminalFrame
            x: commandInput.mapToItem(terminalFrame, 0, 0).x
            y: commandBar.y - height - 4
            width: commandInput.width
            height: Math.min(completionList.contentHeight + 8, 200)
            padding: 4
            closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
            background: Rectangle {
                color: Theme.surface
                border.color: Theme.border
                border.width: 1
                radius: Theme.radiusSmall
            }

            contentItem: ListView {
                id: completionList
                clip: true
                model: root.runner ? root.runner.commandCompletions : []
                currentIndex: root.completionIndex
                spacing: 2

                delegate: ItemDelegate {
                    id: completionDelegate

                    required property string modelData
                    width: completionList.width
                    height: 30
                    leftPadding: 10
                    rightPadding: 10
                    highlighted: index === root.completionIndex || hovered
                    onClicked: root.applyCommandCompletion(modelData)

                    contentItem: Text {
                        text: completionDelegate.modelData
                        color: completionDelegate.highlighted ? Theme.textBright : Theme.text
                        font.family: Theme.monoFamily
                        font.pixelSize: 13
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }

                    background: Rectangle {
                        color: completionDelegate.highlighted ? Theme.surface3 : Theme.transparent
                        radius: Theme.radiusSmall
                    }
                }
            }
        }

        RowLayout {
            id: commandBar

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 8
            spacing: 8

            TextField {
                id: commandInput

                Layout.fillWidth: true
                placeholderText: root.runner ? "Enter a server command..." : "error: runner is null"
                enabled: root.runner !== null
                color: Theme.text
                placeholderTextColor: Theme.subtext
                selectionColor: Theme.selection
                selectedTextColor: Theme.textBright
                leftPadding: 12
                rightPadding: 12
                onTextEdited: {
                    root.resetCompletionCycle();
                    root.requestedCompletionText = "";
                    root.completionIndex = -1;
                    completionPopup.close();
                    if (root.runner && root.runner.completionBridgeReady && text.length > 0)
                        completionDebounce.restart();
                }
                onCursorPositionChanged: {
                    if (root.applyingCompletionCycle)
                        return;

                    root.resetCompletionCycle();
                    if (activeFocus && text.length > 0 && root.runner &&
                            root.runner.completionBridgeReady) {
                        root.requestedCompletionText = "";
                        root.completionIndex = -1;
                        completionPopup.close();
                        completionDebounce.restart();
                    }
                }
                onActiveFocusChanged: {
                    if (!activeFocus) {
                        root.resetCompletionCycle();
                        completionPopup.close();
                    }
                }
                onAccepted: {
                    completionDebounce.stop();
                    root.resetCompletionCycle();
                    root.requestedCompletionText = "";
                    root.completionIndex = -1;
                    completionPopup.close();
                    if (root.runner)
                        root.runner.sendCommand(text);
                    text = "";
                }
                Keys.priority: Keys.BeforeItem
                Keys.onPressed: function(event) {
                    if (root.runner && root.runner.completionBridgeReady) {
                        var completions = root.runner.commandCompletions;
                        if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
                            completionDebounce.stop();
                            if (completionPopup.visible && completions.length > 0) {
                                var direction = event.key === Qt.Key_Backtab ||
                                    (event.modifiers & Qt.ShiftModifier) ? -1 : 1;
                                root.cycleCommandCompletion(direction);
                            } else {
                                root.requestCommandCompletions();
                            }
                            event.accepted = true;
                            return;
                        }
                        if (completionPopup.visible &&
                                (event.key === Qt.Key_Down || event.key === Qt.Key_Up)) {
                            root.resetCompletionCycle();
                            var count = completions.length;
                            if (count > 0) {
                                if (event.key === Qt.Key_Down)
                                    root.completionIndex = (root.completionIndex + 1) % count;
                                else
                                    root.completionIndex = (root.completionIndex <= 0)
                                        ? count - 1 : root.completionIndex - 1;
                            }
                            event.accepted = true;
                            return;
                        }
                        if (event.key === Qt.Key_Escape && completionPopup.visible) {
                            root.resetCompletionCycle();
                            completionPopup.close();
                            root.completionIndex = -1;
                            event.accepted = true;
                            return;
                        }
                    }
                    if (event.key === Qt.Key_C && (event.modifiers & Qt.ControlModifier)) {
                        if (root.runner)
                            root.runner.interrupt();

                        event.accepted = true;
                    }
                }

                background: Rectangle {
                    radius: 0
                    color: Theme.surface
                    border.width: commandInput.activeFocus ? 1 : 0
                    border.color: Theme.borderFocus

                    Behavior on radius { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                }

            }

            ThemedButton {
                text: "Stop"
                enabled: root.runner !== null && root.runner.running
                buttonColor: Theme.failureMuted
                buttonHoverColor: Theme.failure
                buttonPressedColor: Theme.failureMuted
                onClicked: {
                    if (root.runner) {
                        root.runner.stop();
                    }
                }
            }

        }

    }

}
