# SPDX-License-Identifier: Apache-2.0
"""Pybind shim.

Import pybind shim for the timeline atoms, enums and classes (Item etc.).

For backwards compatibility all of these names are also available from
xstudio.core, which re-exports them.
"""

import sys

# xstudio.core owns the CAF message type registry that the timeline module
# registers its types with.
import xstudio.core.__pybind_xstudio

from xstudio.timeline_core.__pybind_xstudio_timeline import *
from xstudio.timeline_core import __pybind_xstudio_timeline as _timeline_module

# If xstudio.timeline_core is imported before xstudio.core, xstudio.core is
# (partially) initialised while importing the pybind module above and its
# 'from xstudio.timeline_core import *' sees an empty module. Make sure
# xstudio.core gets the timeline names whichever import order is used.
_core = sys.modules.get("xstudio.core")
__all__ = [_n for _n in dir(_timeline_module) if not _n.startswith("_")]
if _core is not None:
    for _name in __all__:
        setattr(_core, _name, getattr(_timeline_module, _name))
