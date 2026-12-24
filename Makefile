# Project Name
TARGET = PWM-Fuzz

# Configure for debugging
# common configurations:
# use DEBUG = 1 and OPT = -Og for debugging
# or DEBUG = 0 and OPT = -O3 for performance
DEBUG = 1
OPT = -O2

#(optional) use the bootloader
# APP_TYPE=BOOT_SRAM

# Sources
CPP_SOURCES = src/main.cpp src/lm386.cpp src/cd40106.cpp src/rc_network.cpp
LIBDAISY_DIR = ../libDaisy

DAISYSP_DIR = ../DaisySP

# (optional) Add DaisySP
# DAISYSP_DIR = ../path/to/DaisySP
# USE_DAISYSP_LGPL=1

# (optional) Includes FatFS source files within project.
USE_FATFS = 1

# Core location, and generic Makefile.
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core

include $(SYSTEM_FILES_DIR)/Makefile

# USB CDC driver access for non-blocking logger
C_INCLUDES += -I$(LIBDAISY_DIR)/Middlewares/Patched/ST/STM32_USB_Device_Library/Class/CDC/Inc 
