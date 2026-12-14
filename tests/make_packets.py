#!/usr/bin/env python3
# FreeHEIC - converts a video file into the packet dump read by hevc_stream_test.
# SPDX-License-Identifier: LGPL-3.0-or-later
#
#   pip install av
#   python make_packets.py input.mp4 packets.bin            # length-prefixed + hvcC
#   python make_packets.py input.hevc packets.bin           # Annex-B elementary stream
import struct
import sys

import av


def main(src, dst):
    with av.open(src) as container, open(dst, "wb") as out:
        stream = container.streams.video[0]
        extradata = stream.codec_context.extradata or b""
        out.write(struct.pack("<I", len(extradata)))
        out.write(extradata)
        count = 0
        for i, packet in enumerate(container.demux(stream)):
            data = bytes(packet)
            if not data:
                continue
            pts = packet.pts if packet.pts is not None else i
            out.write(struct.pack("<qI", pts, len(data)))
            out.write(data)
            count += 1
        print(f"wrote {count} packets, extradata {len(extradata)} bytes")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
