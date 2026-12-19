# Take one still picture with a Raspberry Pi camera and save it as demo.jpg
# in the current folder. It shows no preview, so it works over SSH and on a
# Pi with no screen.
#
# Connect the camera with the Pi switched off, then switch it on.
# "rpicam-hello --list-cameras" should list it.
#
# Run it with "python3 camera_snapshot.py", or open it in Thonny and click
# Run. It also prints the picture's pixels as a numpy array.
#
# The code below is Raspberry Pi's own example, unchanged: capture_headless.py
# from https://github.com/raspberrypi/picamera2-examples
# (c) 2021 Raspberry Pi, BSD 2-Clause licence. See README.md.
# Picamera2 and libcamera come from the Raspberry Pi archive through apt.
# Do not install picamera2 with pip: that version does not work with the
# Pi's camera stack.

from picamera2 import Picamera2

picam2 = Picamera2()
config = picam2.create_still_configuration()
picam2.configure(config)

picam2.start()

np_array = picam2.capture_array()
print(np_array)
picam2.capture_file("demo.jpg")
picam2.stop()
