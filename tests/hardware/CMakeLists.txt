# FeelPath hardware tests: one standalone test per component (lidar, sonar, haptic).
cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(feelpath_hw_tests)
