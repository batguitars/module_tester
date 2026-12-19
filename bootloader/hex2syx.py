#!/usr/bin/env python3
"""Converts a firmware .hex file to a SysEx file for the MIDI bootloader.

usage: hex2syx.py module_tester.hex module_tester.syx

Each message contains a page of the flash, then its checksum. The last message
starts the new firmware. Send them with a pause of 250ms after each one.
"""

import sys

PAGE_SIZE = 256  # SPM_PAGESIZE of the ATmega644 and 644P.
BOOTLOADER_ADDRESS = 0xfc00
# Manufacturer (Mutable Instruments) and product, as in bootloader.cc.
HEADER = bytes([0xf0, 0x00, 0x21, 0x02, 0x00, 0x7f])
WRITE_PAGE = bytes([0x7e, 0x00])
START = bytes([0x7f, 0x00])
END = bytes([0xf7])


def load_hex(file_name):
  data = bytearray()
  ended = False
  with open(file_name) as f:
    for number, line in enumerate(f, 1):
      line = line.strip()
      if not line:
        continue
      try:
        if line[0] != ':':
          raise ValueError
        record = bytes.fromhex(line[1:])
        if len(record) != record[0] + 5 or sum(record) & 0xff:
          raise ValueError
      except (ValueError, IndexError):
        sys.exit('%s:%d: not a valid .hex line' % (file_name, number))
      address = record[1] << 8 | record[2]
      record_type = record[3]
      if record_type == 0:
        end = address + record[0]
        if end > BOOTLOADER_ADDRESS:
          sys.exit('%s: too large, or contains the bootloader' % file_name)
        data.extend(b'\xff' * (end - len(data)))
        data[address:end] = record[4:-1]
      elif record_type == 1:
        ended = True
      elif record_type in (2, 4) and any(record[4:-1]):
        sys.exit('%s: addresses above 64KB' % file_name)
  if not data or not ended:
    sys.exit('%s: empty or incomplete' % file_name)
  return data


def nibbles(data):
  return bytes(x for byte in data for x in (byte >> 4, byte & 0x0f))


def convert(data):
  messages = []
  for i in range(0, len(data), PAGE_SIZE):
    page = bytes(data[i:i + PAGE_SIZE]).ljust(PAGE_SIZE, b'\xff')
    checksum = bytes([sum(page) & 0xff])
    messages.append(HEADER + WRITE_PAGE + nibbles(page + checksum) + END)
  messages.append(HEADER + START + END)
  return b''.join(messages)


def main():
  if len(sys.argv) != 3:
    sys.exit(__doc__)
  syx = convert(load_hex(sys.argv[1]))
  with open(sys.argv[2], 'wb') as f:
    f.write(syx)


if __name__ == '__main__':
  main()
