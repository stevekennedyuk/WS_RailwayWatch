#!/usr/bin/env python3
"""Desktop reference client for the same GATT contract used by mobile apps.
Install bleak in a virtual environment; hold KEY, enter the watch passkey when
asked by the OS, then run: python companion.py --sync --message 'Train at 17:42'
"""
import argparse
import asyncio
import datetime
import struct
import time

SERVICE = 'f9ba1000-8c7d-4f7e-9a31-2ba9d5016900'
COMMAND = 'f9ba1001-8c7d-4f7e-9a31-2ba9d5016900'
STATUS = 'f9ba1002-8c7d-4f7e-9a31-2ba9d5016900'


def time_packet(epoch, offset):
    if not 946684800 <= epoch <= 4102444799 or not -720 <= offset <= 840:
        raise ValueError('Time or UTC offset outside supported range')
    return struct.pack('<BIh', 1, epoch, offset)


def message_packets(message, uid):
    # Deliberately replace unsupported glyphs before sending to the ASCII font.
    text = bytes(c if 32 <= c <= 126 else 63 for c in message.encode('ascii', 'replace'))[:120]
    if not text or not 1 <= uid <= 0xffffffff:
        raise ValueError('Message must have text and a nonzero 32-bit ID')
    packets = []
    for start in range(0, len(text), 15):
        packets.append(struct.pack('<BI', 0x10 if start == 0 else 0x11, uid) + text[start:start + 15])
    packets.append(struct.pack('<BI', 0x12, uid))
    return packets


async def main(args):
    from bleak import BleakClient, BleakScanner
    device = await BleakScanner.find_device_by_filter(
        lambda d, ad: SERVICE in [s.lower() for s in ad.service_uuids], timeout=15)
    if device is None:
        raise RuntimeError('Railway Watch not found')
    async with BleakClient(device, pair=True, timeout=90) as client:
        updates = asyncio.Queue()
        def status_changed(_, data):
            if len(data) == 20:
                updates.put_nowait(bytes(data))
        await client.start_notify(STATUS, status_changed)
        current = bytes(await client.read_gatt_char(STATUS))
        if len(current) != 20 or current[0] != 1:
            raise RuntimeError('Unsupported watch protocol')
        sequence = struct.unpack_from('<I', current, 4)[0]

        async def send(packet):
            nonlocal sequence
            await client.write_gatt_char(COMMAND, packet, response=True)
            # An ATT write response only means queued. Wait for application ACK.
            async with asyncio.timeout(10):
                while True:
                    status = await updates.get()
                    received = struct.unpack_from('<I', status, 4)[0]
                    if received == sequence:
                        continue
                    sequence = received
                    if status[1] != packet[0] or status[2] != 0:
                        raise RuntimeError(f'Watch rejected command: opcode={status[1]} result={status[2]}')
                    return

        if args.sync:
            offset = int(datetime.datetime.now().astimezone().utcoffset().total_seconds() // 60)
            await send(time_packet(int(time.time()), offset))
        if args.message:
            uid = int(time.time()) & 0xffffffff or 1
            for packet in message_packets(args.message, uid):
                await send(packet)
        if args.dismiss:
            await send(struct.pack('<BI', 0x13, args.dismiss))
        if args.seconds is not None:
            await send(bytes([3, int(args.seconds == 'show')]))
        print('Watch accepted commands. Display updates at its next refresh slot.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sync', action='store_true')
    parser.add_argument('--message')
    parser.add_argument('--dismiss', type=int, metavar='ID')
    parser.add_argument('--seconds', choices=['show', 'hide'])
    asyncio.run(main(parser.parse_args()))
