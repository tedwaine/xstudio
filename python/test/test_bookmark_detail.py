# SPDX-License-Identifier: Apache-2.0
import unittest
from datetime import timedelta

from xstudio.core import BookmarkDetail, FrameRate, FrameRateDuration, MediaReference


class BookmarkDetailFrameTests(unittest.TestCase):
    def detail(self, fps=24):
        detail = BookmarkDetail()
        reference = MediaReference()
        reference.set_duration(FrameRateDuration(240, FrameRate(fps)))
        detail.media_reference = reference
        return detail

    def test_frame_positions_and_preserved_duration(self):
        for fps in (24, 25, 30):
            with self.subTest(fps=fps):
                detail = self.detail(fps)
                detail.start_frame = fps
                detail.end_frame = fps * 3
                self.assertEqual(detail.start, timedelta(seconds=1))
                self.assertEqual(detail.duration, timedelta(seconds=2))
                self.assertEqual(detail.start_frame, fps)
                self.assertEqual(detail.end_frame, fps * 3)

                detail.start_frame = fps * 2
                self.assertEqual(detail.duration, timedelta(seconds=2))
                self.assertEqual(detail.end_frame, fps * 4)
                detail.end_frame = detail.start_frame
                self.assertEqual(detail.duration, timedelta(0))

    def test_missing_start(self):
        detail = self.detail()
        detail.end_frame = 24
        self.assertEqual(detail.duration, timedelta(seconds=1))

    def test_fractional_rate(self):
        detail = self.detail(24000 / 1001)
        detail.start_frame = 24
        detail.end_frame = 48
        self.assertEqual(detail.start, timedelta(seconds=1.001))
        self.assertEqual(detail.duration, timedelta(seconds=1.001))
        self.assertEqual(detail.end_frame, 48)

    def test_end_before_start_moves_start(self):
        detail = self.detail()
        detail.start_frame = 48
        detail.end_frame = 24
        self.assertEqual(detail.start_frame, 24)
        self.assertEqual(detail.end_frame, 24)
        self.assertEqual(detail.duration, timedelta(0))

    def test_invalid_positions_do_not_modify_detail(self):
        detail = self.detail()
        detail.start_frame = 24
        detail.end_frame = 48
        for name, value in (("start_frame", -1), ("end_frame", -1)):
            with self.subTest(name=name, value=value):
                with self.assertRaises(ValueError):
                    setattr(detail, name, value)
                self.assertEqual(detail.start_frame, 24)
                self.assertEqual(detail.end_frame, 48)
        with self.assertRaises(TypeError):
            detail.start_frame = 1.5
        detail.media_reference = None
        for name in ("start_frame", "end_frame"):
            with self.assertRaises(ValueError):
                setattr(detail, name, 0)

    def test_invalid_rate(self):
        detail = self.detail()
        reference = detail.media_reference
        reference.set_rate(FrameRate())
        detail.media_reference = reference
        with self.assertRaises(ValueError):
            detail.start_frame = 1

    def test_frame_conversion_overflow(self):
        detail = self.detail(0.1)
        with self.assertRaisesRegex(ValueError, "out of range"):
            detail.start_frame = 2**31 - 1
        self.assertIsNone(detail.start)
