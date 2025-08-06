#!/bin/bash

# Script to run 5G MBS UE with PCAP file from Amarisoft gNB
# Usage: ./run_with_pcap.sh <pcap_file> [service_id]

PCAP_FILE="$1"
SERVICE_ID="${2:-12345}"

if [ -z "$PCAP_FILE" ]; then
    echo "Usage: $0 <pcap_file> [service_id]"
    echo ""
    echo "Examples:"
    echo "  $0 amarisoft_capture.pcap"
    echo "  $0 amarisoft_capture.pcap 54321"
    echo ""
    exit 1
fi

if [ ! -f "$PCAP_FILE" ]; then
    echo "Error: PCAP file '$PCAP_FILE' not found"
    exit 1
fi

echo "=============================================="
echo "Running 5G MBS UE with PCAP file"
echo "=============================================="
echo "PCAP file: $PCAP_FILE"
echo "MBS Service ID: $SERVICE_ID"
echo ""

# Check if the PCAP contains raw IQ data or Ethernet frames
PCAP_INFO=$(file "$PCAP_FILE")
echo "PCAP file info: $PCAP_INFO"

# Determine file format
if echo "$PCAP_INFO" | grep -q "tcpdump"; then
    echo "Detected tcpdump/Ethernet PCAP format"
    
    # Check if we can extract IQ data directly
    if command -v tshark &> /dev/null; then
        echo "Analyzing PCAP content with tshark..."
        tshark -r "$PCAP_FILE" -T fields -e frame.number | head -5
        
        # For Amarisoft, IQ data might be in UDP packets
        echo ""
        echo "Looking for UDP streams that might contain IQ data..."
        tshark -r "$PCAP_FILE" -T fields -e udp.port | sort | uniq -c | head -10
    fi
    
    echo ""
    echo "Note: If this PCAP contains Ethernet frames, you may need to:"
    echo "1. Extract IQ data from UDP payload using tshark"
    echo "2. Convert to complex float format"
    echo "3. Or use the zmq_remote_rx tool with network replay"
    echo ""
    
    # Try ZMQ approach if available
    if [ -f "../lib/examples/zmq_remote_rx" ]; then
        echo "Attempting to use ZMQ approach..."
        TEMP_CONFIG="/tmp/ue_mbs_zmq.conf"
        
        cat > "$TEMP_CONFIG" << EOF
[rf]
dl_earfcn = 632000
device_name = zmq
device_args = rx_port=tcp://localhost:2001,base_srate=30.72e6
nof_antennas = 1

[nr]
band = 78
srate = 30.72e6

[mbs]
service_id = $SERVICE_ID
session_id = 1
multicast_ip = 239.1.1.1
multicast_port = 4321

[log]
level = info
filename = /tmp/ue_mbs_zmq.log
EOF

        echo "Starting ZMQ receiver (run this in another terminal):"
        echo "../lib/examples/zmq_remote_rx -p 2001 -f $PCAP_FILE"
        echo ""
        echo "Then run: ../build/src/srsue_mbs $TEMP_CONFIG"
        
    fi
    
else
    echo "Assuming raw IQ format"
    
    # Create configuration for raw IQ file
    TEMP_CONFIG="/tmp/ue_mbs_raw.conf"
    
    cat > "$TEMP_CONFIG" << EOF
[rf]
dl_earfcn = 632000
device_name = file
device_args = rx_filename=$PCAP_FILE,rx_format=cf,rx_rate=30.72e6
nof_antennas = 1

[nr]
band = 78
srate = 30.72e6

[mbs]
service_id = $SERVICE_ID
session_id = 1
multicast_ip = 239.1.1.1
multicast_port = 4321

[log]
level = info
filename = /tmp/ue_mbs_file.log

[pcap]
enable = true
filename = /tmp/ue_mbs_output.pcap
EOF

    echo "Created configuration: $TEMP_CONFIG"
    echo ""
    
    if [ -f "../build/src/srsue_mbs" ]; then
        echo "Starting MBS UE with file input..."
        echo "Command: ../build/src/srsue_mbs -s $SERVICE_ID $TEMP_CONFIG"
        echo ""
        
        ../build/src/srsue_mbs -s "$SERVICE_ID" "$TEMP_CONFIG"
        
    else
        echo "srsue_mbs not found. Build first:"
        echo "cd /home/paul/srsRAN_4G/srsue_mbs && mkdir -p build && cd build && cmake .. && make"
    fi
fi

echo ""
echo "=============================================="
echo "Additional tools for PCAP analysis:"
echo "=============================================="
echo ""
echo "1. View PCAP contents:"
echo "   wireshark $PCAP_FILE"
echo ""
echo "2. Extract UDP payload (if IQ data in UDP):"
echo "   tshark -r $PCAP_FILE -T fields -e data | xxd -r -p > iq_data.bin"
echo ""
echo "3. Convert to complex float if needed:"
echo "   # Use GNU Radio or custom script to convert"
echo ""
echo "4. Monitor multicast output:"
echo "   socat UDP4-RECV:4321,ip-add-membership=239.1.1.1:0.0.0.0 STDOUT"
