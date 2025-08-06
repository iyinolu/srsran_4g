#!/bin/bash

# Test script for 5G MBS UE with Amarisoft gNB
# This script demonstrates the setup needed to receive MBS traffic

echo "==================================================="
echo "       5G MBS UE Test with Amarisoft gNB"
echo "==================================================="

# Check if USRP is connected
echo "Checking USRP connectivity..."
if command -v uhd_find_devices &> /dev/null; then
    uhd_find_devices
    if [ $? -eq 0 ]; then
        echo "✓ USRP detected"
    else
        echo "✗ No USRP found - please connect USRP device"
        exit 1
    fi
else
    echo "✗ UHD not installed - please install UHD drivers"
    exit 1
fi

# Configuration parameters for Amarisoft gNB
BAND=78                    # n78 band (3.5 GHz)
ARFCN=632000              # 3.5 GHz center frequency  
MBS_SERVICE_ID=12345      # MBS Service ID to receive
MULTICAST_IP=239.1.1.1    # Multicast output IP
MULTICAST_PORT=4321       # Multicast output port
RX_GAIN=40                # RX gain in dB

echo ""
echo "Configuration:"
echo "  Band: n${BAND}"
echo "  ARFCN: ${ARFCN}"
echo "  MBS Service ID: ${MBS_SERVICE_ID}"
echo "  Multicast output: ${MULTICAST_IP}:${MULTICAST_PORT}"
echo "  RX Gain: ${RX_GAIN} dB"

# Create temporary configuration file
CONFIG_FILE="/tmp/ue_mbs_test.conf"
cat > ${CONFIG_FILE} << EOF
#####################################################################
# 5G MBS UE Test Configuration for Amarisoft gNB
#####################################################################

[rf]
dl_earfcn = ${ARFCN}
freq_offset = 0
tx_gain = 70
rx_gain = ${RX_GAIN}
device_name = auto
device_args = 
nof_antennas = 1

[nr]
band = ${BAND}
srate = 30.72e6

[mbs]
service_id = ${MBS_SERVICE_ID}
session_id = 1
multicast_ip = ${MULTICAST_IP}
multicast_port = ${MULTICAST_PORT}

[phy]
nof_phy_threads = 1
equalizer_mode = mmse
snr_ema_coeff = 0.1

[log]
level = info
filename = /tmp/ue_mbs_test.log

[pcap]
enable = true
filename = /tmp/ue_mbs_test.pcap
EOF

echo "✓ Configuration file created: ${CONFIG_FILE}"

# Set up multicast listening (optional)
echo ""
echo "Setting up multicast listener..."
if command -v socat &> /dev/null; then
    echo "Starting multicast listener on ${MULTICAST_IP}:${MULTICAST_PORT}"
    echo "  Use: socat UDP4-RECV:${MULTICAST_PORT},ip-add-membership=${MULTICAST_IP}:0.0.0.0 STDOUT"
    echo "  (Run this in another terminal to see received MBS data)"
else
    echo "Install socat for multicast data monitoring: sudo apt install socat"
fi

echo ""
echo "==================================================="
echo "Ready to start 5G MBS UE"
echo "==================================================="
echo ""
echo "Amarisoft gNB Configuration Requirements:"
echo "1. Configure MBS service with ID ${MBS_SERVICE_ID}"
echo "2. Enable SIB13 transmission with MBS session info"
echo "3. Set up G-RNTI for multicast transmission"
echo "4. Configure PDCCH search space for G-RNTI"
echo "5. Transmit MBS data on PDSCH"
echo ""
echo "Example Amarisoft gNB config snippet:"
echo "mbs: {"
echo "  services: ["
echo "    {"
echo "      service_id: ${MBS_SERVICE_ID},"
echo "      session_id: 1,"
echo "      g_rnti: 0xFFF5,"
echo "      multicast_address: \"${MULTICAST_IP}\","
echo "      port: ${MULTICAST_PORT}"
echo "    }"
echo "  ]"
echo "}"
echo ""

# Check if srsue_mbs binary exists
if [ -f "../build/src/srsue_mbs" ]; then
    echo "Starting 5G MBS UE..."
    echo "Command: ../build/src/srsue_mbs -s ${MBS_SERVICE_ID} -a ${MULTICAST_IP} -p ${MULTICAST_PORT} ${CONFIG_FILE}"
    echo ""
    echo "Press Ctrl+C to stop"
    echo ""
    
    # Run the MBS UE
    ../build/src/srsue_mbs -s ${MBS_SERVICE_ID} -a ${MULTICAST_IP} -p ${MULTICAST_PORT} ${CONFIG_FILE}
    
else
    echo "srsue_mbs binary not found. Please build first:"
    echo "  cd /home/paul/srsRAN_4G/srsue_mbs"
    echo "  mkdir build && cd build"
    echo "  cmake .. && make"
    echo ""
    echo "Then run this test script again."
fi

# Cleanup
if [ -f "${CONFIG_FILE}" ]; then
    rm -f "${CONFIG_FILE}"
    echo "Cleaned up temporary configuration file"
fi

echo ""
echo "Test completed."
