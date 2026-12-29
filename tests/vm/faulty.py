# SPDX-License-Identifier: GPL-3.0-or-later
# A plugin for nbdkit that behaves like a bad USB drive.
import errno
import nbdkit

API_VERSION = 2
options = {}
store = bytearray()
# Writes to this place fail: a few times on a "flaky" drive, always on a "dead" one. The kernel repeats a command by itself first.
FAILING = 100 * 1024 * 1024
failures = 12
WORN = [(200 * 1024 * 1024, 4096), (450 * 1024 * 1024 + 8192, 1024)]


def config(key, value):
	options[key] = value


def config_complete():
	global store
	size = int(options["size"][:-1]) << {"M": 20, "G": 30}[options["size"][-1]]
	options["claimed"] = size
	store = bytearray(size // 4 if options["kind"] in ("fake", "short") else size)


def thread_model():
	return nbdkit.THREAD_MODEL_SERIALIZE_ALL_REQUESTS


def open(readonly):
	return 1


def get_size(handle):
	return options["claimed"]


# A fake drive starts again from the beginning when its memory is full.
def pieces(offset, count):
	done = 0
	if options["kind"] == "short":
		count = max(0, min(count, len(store) - offset))
	while done < count:
		at = (offset + done) % len(store)
		length = min(count - done, len(store) - at)
		yield done, at, length
		done += length


def pread(handle, buffer, offset, flags):
	buffer[:] = bytes(len(buffer))
	for done, at, length in pieces(offset, len(buffer)):
		buffer[done:done + length] = store[at:at + length]
	if options["kind"] == "worn":
		for start, length in WORN:
			for position in range(max(start, offset), min(start + length, offset + len(buffer)), 512):
				buffer[position - offset] ^= 0x10


def pwrite(handle, buffer, offset, flags):
	global failures
	if options["kind"] in ("flaky", "dead") and offset <= FAILING < offset + len(buffer) and any(buffer):
		if options["kind"] == "dead" or failures > 0:
			failures -= 1
			nbdkit.set_error(errno.EIO)
			raise RuntimeError("no contact")
	for done, at, length in pieces(offset, len(buffer)):
		store[at:at + length] = buffer[done:done + length]


def flush(handle, flags):
	pass


def zero(handle, count, offset, flags):
	pwrite(handle, bytes(count), offset, 0)


def trim(handle, count, offset, flags):
	pass
