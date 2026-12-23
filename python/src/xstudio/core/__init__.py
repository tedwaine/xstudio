# SPDX-License-Identifier: Apache-2.0
"""Pybind shim.

Import pybind shim.
"""

from xstudio.core.__pybind_xstudio import *

# The timeline atoms, enums and classes live in xstudio.timeline_core but are
# re-exported here so that existing code importing them from xstudio.core
# keeps working.
from xstudio.timeline_core import *
