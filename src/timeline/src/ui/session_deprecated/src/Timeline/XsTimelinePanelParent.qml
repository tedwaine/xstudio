// SPDX-License-Identifier: Apache-2.0
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import xstudio.qml.helpers 1.0
import xstudio.qml.models 1.0
import xstudio.qml.viewport 1.0
import xstudio.qml.clipboard 1.0
import xstudio.qml.session 1.0

import Timeline 1.0

import xStudio 1.0

Item {

    id: panel
    anchors.fill: parent

    // The actor of the timeline shown in the panel. This is the timeline that is being
    // viewed or, if something that is not a timeline is being viewed, the last timeline
    // that was viewed.
    property string viewedTimelineActor: ""

    XsPreference {
        id: __show_clip_handles
        path: "/core/sequence/show_clip_handles"
    }
    property alias show_clip_handles: __show_clip_handles.value

    XsPreference {
        id: __show_edit_indicator
        path: "/core/sequence/show_edit_indicator"
    }
    property alias show_edit_indicator: __show_edit_indicator.value


    Clipboard {
      id: clipboard
    }

    property alias clipboard: clipboard

    ColumnLayout {
        anchors.fill: parent
        spacing: 1
        Repeater {
            // Each XsTimelinePanel has its own model of the timeline content. If the timeline
            // changes we make a new panel (and model) for it.
            model: [viewedTimelineActor]
            XsTimelinePanel {
                Layout.fillWidth: true
                Layout.fillHeight: true
                timelineActorAddr: modelData
                objectName: "XsTimelinePanel"
            }
        }
    }

    // The viewed container can be a timeline, or a playlist etc. We only change the timeline
    // that we show if a timeline is viewed.
    function updateViewedTimeline() {
        if (viewedContainerActor && viewedContainer.values.typeRole === "Timeline") {
            viewedTimelineActor = viewedContainerActor
            forceActiveFocus()
        }
    }

    property var viewedContainerActorWatcher: viewedContainerActor
    onViewedContainerActorWatcherChanged: updateViewedTimeline()

    property var viewedContainerType: viewedContainer.values.typeRole
    onViewedContainerTypeChanged: updateViewedTimeline()

    Component.onCompleted: updateViewedTimeline()

    // We need to enact some tricky logic here. If a timeline is selected for
    // playing in the viewport, then timelinePlayhead should be connected to 
    // the playhead of that timeline.
    // If something other than a timeline is selected for playing, but we 
    // already have loaded a timeline into the TimelineUI panel, then 
    // timelinePlayhead should remain connected to the playhead of the timeline.
    property alias timelinePlayhead: timelinePlayhead
    property bool isPlayheadActive: currentPlayhead.playheadActor == timelinePlayhead.playheadActor

    XsSessionModelNode {
        id: __timelineModelData
        rootActor: viewedTimelineActor
    }

    XsPlayhead {
        id: timelinePlayhead
        playheadActor: __timelineModelData.values.activePlayheadActorRole
    }

}