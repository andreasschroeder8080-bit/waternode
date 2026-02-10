#!/bin/bash

# WaterNode V5.0 PWA - Deployment Script
# This script automates the upload process

set -e  # Exit on error

echo "🌊 WaterNode V5.0 PWA - Deployment Script"
echo "=========================================="
echo ""

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Check if PlatformIO is installed
if ! command -v pio &> /dev/null; then
    echo -e "${RED}❌ PlatformIO not found!${NC}"
    echo "Please install PlatformIO first:"
    echo "https://platformio.org/install"
    exit 1
fi

echo -e "${GREEN}✅ PlatformIO found${NC}"
echo ""

# Function to prompt user
prompt_yes_no() {
    while true; do
        read -p "$1 (y/n): " yn
        case $yn in
            [Yy]* ) return 0;;
            [Nn]* ) return 1;;
            * ) echo "Please answer yes or no.";;
        esac
    done
}

# Step 1: Install dependencies
echo -e "${BLUE}Step 1: Installing dependencies...${NC}"
pio pkg install
echo -e "${GREEN}✅ Dependencies installed${NC}"
echo ""

# Step 2: Upload filesystem
echo -e "${BLUE}Step 2: Upload filesystem (PWA files)${NC}"
if prompt_yes_no "Upload filesystem to ESP32?"; then
    echo "Uploading filesystem..."
    echo -e "${YELLOW}⚠️  If upload fails, hold BOOT button on ESP32${NC}"
    pio run --target uploadfs
    echo -e "${GREEN}✅ Filesystem uploaded${NC}"
else
    echo -e "${YELLOW}⚠️  Skipped filesystem upload${NC}"
fi
echo ""

# Step 3: Upload firmware
echo -e "${BLUE}Step 3: Upload firmware${NC}"
if prompt_yes_no "Upload firmware to ESP32?"; then
    echo "Uploading firmware..."
    echo -e "${YELLOW}⚠️  If upload fails, hold BOOT button on ESP32${NC}"
    pio run --target upload
    echo -e "${GREEN}✅ Firmware uploaded${NC}"
else
    echo -e "${YELLOW}⚠️  Skipped firmware upload${NC}"
fi
echo ""

# Step 4: Monitor serial output
echo -e "${BLUE}Step 4: Monitor serial output${NC}"
if prompt_yes_no "Open serial monitor?"; then
    echo ""
    echo -e "${GREEN}==================================${NC}"
    echo -e "${GREEN}Starting Serial Monitor...${NC}"
    echo -e "${GREEN}Look for IP address and server status${NC}"
    echo -e "${GREEN}Press Ctrl+C to exit${NC}"
    echo -e "${GREEN}==================================${NC}"
    echo ""
    sleep 2
    pio device monitor
else
    echo ""
    echo -e "${GREEN}==================================${NC}"
    echo -e "${GREEN}✅ Deployment Complete!${NC}"
    echo -e "${GREEN}==================================${NC}"
    echo ""
    echo "To view serial output:"
    echo -e "  ${BLUE}pio device monitor${NC}"
    echo ""
    echo "To access dashboard:"
    echo -e "  ${BLUE}http://<ESP32_IP>${NC}"
    echo -e "  ${BLUE}http://waternode.local${NC}"
    echo ""
    echo -e "${YELLOW}Check serial monitor for IP address!${NC}"
fi

exit 0
