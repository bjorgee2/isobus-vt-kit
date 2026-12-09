# Smallest ESP-IDF project using isobus-vt-kit: one screen on the tractor's VT.
# Copy this folder to start a new project (see main/idf_component.yml).
#
#   idf.py set-target esp32s3
#   idf.py build flash monitor
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(hello_vt)
