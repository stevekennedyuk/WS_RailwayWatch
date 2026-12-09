import importlib.util
from pathlib import Path
import struct
import unittest

spec = importlib.util.spec_from_file_location('companion', Path(__file__).parents[1] / 'tools' / 'companion.py')
companion = importlib.util.module_from_spec(spec)
spec.loader.exec_module(companion)


class PacketTests(unittest.TestCase):
    def test_time(self):
        self.assertEqual(companion.time_packet(946684800, -60), struct.pack('<BIh', 1, 946684800, -60))
        for epoch, offset in [(0, 0), (4102444800, 0), (946684800, 841), (946684800, -721)]:
            with self.assertRaises(ValueError):
                companion.time_packet(epoch, offset)

    def test_fragments(self):
        packets = companion.message_packets('x' * 200, 42)
        self.assertEqual(len(packets), 9)
        self.assertTrue(all(len(p) <= 20 for p in packets))
        self.assertEqual(packets[0][0], 0x10)
        self.assertEqual(packets[-1], struct.pack('<BI', 0x12, 42))
        self.assertEqual(b''.join(p[5:] for p in packets[:-1]), b'x' * 120)

    def test_ascii(self):
        packets = companion.message_packets('Hi\n\u00e9', 1)
        self.assertEqual(packets[0][5:], b'Hi??')
        with self.assertRaises(ValueError):
            companion.message_packets('', 1)
        with self.assertRaises(ValueError):
            companion.message_packets('x', 0)


if __name__ == '__main__':
    unittest.main()
