#!/usr/bin/python3 -I
# SPDX-License-Identifier: GPL-3.0-or-later
"""Starts a PC from a drive image and takes pictures of its screen.

Usage: boot.py <drive.img> <bios|uefi|secure> <output folder> [options] [step]...
Steps:   30           wait for 30 seconds
         shot:name    save name.png
         keys:ret     press keys, separated by commas, e.g. keys:down,ret or keys:ctrl-alt-t
         text:abc     type a text
         still:60     wait until the screen did not change for 5 seconds, at most 60 seconds
Options: --disk=file:size  --disk2=file:size  add internal disks
         --memory=4G  --tpm  --keep (changes to the drive are kept)  --internal (the drive is not on USB)
         --unplugged (starts from the internal disk without the drive)  --keep-vars
         --log=file        saves the serial console
         --follow=file     goes on with the steps that are added to this file, until the step "end"
"""
import json, os, shutil, socket, subprocess, sys, time

KEYS = {" ": "spc", "\n": "ret", "-": "minus", "=": "equal", "/": "slash", ".": "dot", ",": "comma", ";": "semicolon",
	"'": "apostrophe", "\\": "backslash", "[": "bracket_left", "]": "bracket_right", "`": "grave_accent"}
SHIFTED = {"_": "minus", "+": "equal", "?": "slash", ">": "dot", "<": "comma", ":": "semicolon", '"': "apostrophe", "|": "backslash",
	"!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "&": "7", "*": "8", "(": "9", ")": "0", "~": "grave_accent"}


class Machine:
	def __init__(self, drive, firmware, output, options):
		self.output = output
		os.makedirs(output, exist_ok=True)
		path = os.path.join(output, "monitor.sock")
		if os.path.exists(path):
			os.unlink(path)
		command = ["qemu-system-x86_64", "-enable-kvm", "-cpu", "host", "-smp", "4", "-m", options.get("memory", "4G"), "-display", "none",
			"-vga", "std", "-qmp", f"unix:{path},server,nowait", "-nic", "none", "-device", "qemu-xhci,id=xhci",
			"-device", "usb-tablet,bus=xhci.0", "-rtc", "base=localtime"]
		if "log" in options:
			command += ["-serial", "file:" + options["log"]]
		if firmware == "bios":
			command += ["-machine", "pc"]
		else:
			secure = firmware == "secure"
			variables = os.path.join(output, "vars.fd")
			if not os.path.exists(variables) or "keep-vars" not in options:
				shutil.copy("/usr/share/OVMF/OVMF_VARS_4M.ms.fd" if secure else "/usr/share/OVMF/OVMF_VARS_4M.fd", variables)
			command += ["-machine", "q35,smm=on", "-global", "driver=cfi.pflash01,property=secure,value=on",
				"-global", "ICH9-LPC.disable_s3=1",
				"-drive", "if=pflash,format=raw,unit=0,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M" + (".ms.fd" if secure else ".fd"),
				"-drive", "if=pflash,format=raw,unit=1,file=" + variables] if secure else ["-machine", "q35",
				"-drive", "if=pflash,format=raw,unit=0,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
				"-drive", "if=pflash,format=raw,unit=1,file=" + variables]
		if "unplugged" not in options:
			snapshot = "off" if "keep" in options else "on"
			command += ["-drive", f"if=none,id=stick,format=raw,file={drive},cache=unsafe,snapshot={snapshot}"]
			command += ["-device", "ide-hd,drive=stick,bootindex=1" if "internal" in options else "usb-storage,bus=xhci.0,drive=stick,removable=on,bootindex=1"]
		for number, name in enumerate(("disk", "disk2")):
			if name not in options:
				continue
			file, size = options[name].split(":")
			if not os.path.exists(file):
				subprocess.run(["qemu-img", "create", "-q", "-f", "qcow2", file, size], check=True)
			command += ["-drive", f"if=none,id={name},format=qcow2,file={file},cache=unsafe",
				"-device", f"ide-hd,bus=ide.{number},drive={name},bootindex={2 + number}"]
		self.process = subprocess.Popen(command)
		for _ in range(100):
			try:
				self.socket = socket.socket(socket.AF_UNIX)
				self.socket.connect(path)
				break
			except OSError:
				time.sleep(0.1)
		self.lines = self.socket.makefile("rw")
		self.lines.readline()
		self.ask("qmp_capabilities")

	def ask(self, name, **arguments):
		self.lines.write(json.dumps({"execute": name, "arguments": arguments}) + "\n")
		self.lines.flush()
		while True:
			line = self.lines.readline()
			if not line:
				raise EOFError("the machine stopped")
			answer = json.loads(line)
			if "return" in answer or "error" in answer:
				return answer

	def picture(self):
		path = os.path.join(self.output, "screen.ppm")
		self.ask("screendump", filename=path)
		with open(path, "rb") as file:
			return file.read()

	def still(self, limit):
		last, since, end = None, time.time(), time.time() + limit
		while time.time() < end:
			now = self.picture()
			if now != last:
				last, since = now, time.time()
			elif time.time() - since > 5:
				return
			time.sleep(1)

	def press(self, combination):
		keys = [{"type": "qcode", "data": key} for key in combination.split("-")]
		self.ask("send-key", keys=keys)
		time.sleep(0.08)

	def type(self, text):
		for character in text:
			if character in SHIFTED:
				self.press("shift-" + SHIFTED[character])
			elif character.isupper():
				self.press("shift-" + character.lower())
			else:
				self.press(KEYS.get(character, character))

	def run(self, step):
		name, _, value = step.partition(":")
		if name.isdigit():
			time.sleep(int(name))
		elif name == "shot":
			self.picture()
			subprocess.run(["convert", os.path.join(self.output, "screen.ppm"), os.path.join(self.output, value + ".png")], check=True)
		elif name == "keys":
			for key in value.split(","):
				self.press(key)
		elif name == "text":
			self.type(value.replace("\\n", "\n"))
		elif name == "still":
			self.still(int(value))
		else:
			raise ValueError(step)


def follow(machine, path):
	with open(path) as file:
		while True:
			step = file.readline().rstrip("\n")
			if step == "end":
				return
			if step:
				machine.run(step)
				print("done", step, flush=True)
			else:
				time.sleep(0.2)


def main():
	drive, firmware, output = sys.argv[1:4]
	options = dict((item[2:].partition("=")[::2]) for item in sys.argv[4:] if item.startswith("--"))
	machine = Machine(drive, firmware, output, options)
	try:
		for step in sys.argv[4:]:
			if not step.startswith("--"):
				machine.run(step)
		if "follow" in options:
			follow(machine, options["follow"])
		if "keep" in options or "disk" in options:
			machine.ask("quit")
	finally:
		machine.process.terminate()
		machine.process.wait()


main()
