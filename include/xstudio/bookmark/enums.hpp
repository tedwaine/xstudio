// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <map>
#include "xstudio/utility/enums.hpp"

namespace xstudio::bookmark {

MAKE_ENUM(
    BookmarkRoles,
    5120, 
    authorRole,
    categoryRole,
    colourRole,
    createdEpochRole,
    createdRole,
    durationFrameRole,
    durationRole,
    durationTimecodeRole,
    enabledRole,
    endFrameRole,
    endTimecodeRole,
    focusRole,
    frameFromTimecodeRole,
    frameRole,
    hasAnnotationRole,
    hasNoteRole,
    metadataChangedRole,
    noteRole,
    objectRole,
    ownerRole,
    startFrameRole,
    startRole,
    startTimecodeRole,
    subjectRole,
    thumbnailRole,
    userDataRole,
    userTypeRole,
    uuidRole,
    visibleRole
)

}
