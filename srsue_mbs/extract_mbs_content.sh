#!/bin/bash

# MBS Content Extractor and Player for Amarisoft PCAP files
# This script extracts MBS application data from GTP-U tunnels

PCAP_FILE="$1"
OUTPUT_DIR="${2:-/tmp/mbs_extracted}"

if [ -z "$PCAP_FILE" ]; then
    echo "Usage: $0 <pcap_file> [output_directory]"
    echo ""
    echo "This script extracts MBS content from Amarisoft PCAP files"
    echo "containing GTP-U encapsulated multicast traffic."
    echo ""
    exit 1
fi

if [ ! -f "$PCAP_FILE" ]; then
    echo "Error: PCAP file '$PCAP_FILE' not found"
    exit 1
fi

echo "=============================================="
echo "MBS Content Extractor for Amarisoft PCAP"
echo "=============================================="
echo "Input PCAP: $PCAP_FILE"
echo "Output Dir: $OUTPUT_DIR"
echo ""

# Create output directory
mkdir -p "$OUTPUT_DIR"

echo "Analyzing PCAP structure..."

# Get basic statistics
echo "PCAP Statistics:"
tshark -r "$PCAP_FILE" -q -z conv,ip

echo ""
echo "GTP-U Tunnel Information:"
tshark -r "$PCAP_FILE" -Y "gtp" -T fields -e gtp.teid -e ip.src -e ip.dst -e udp.dstport | sort | uniq -c

echo ""
echo "Multicast Destinations:"
tshark -r "$PCAP_FILE" -Y "ip.dst>=224.0.0.0 and ip.dst<=239.255.255.255" -T fields -e ip.src -e ip.dst -e udp.dstport | sort | uniq -c

echo ""
echo "Extracting MBS application data..."

# Extract raw payload data to multicast address 225.1.0.1
echo "Extracting UDP payload to 225.1.0.1:1234..."
tshark -r "$PCAP_FILE" -Y "gtp and ip.dst==225.1.0.1 and udp.dstport==1234" \
       -T fields -e data.data | xxd -r -p > "$OUTPUT_DIR/mbs_content_raw.bin"

if [ -s "$OUTPUT_DIR/mbs_content_raw.bin" ]; then
    FILESIZE=$(stat --printf="%s" "$OUTPUT_DIR/mbs_content_raw.bin")
    echo "✓ Extracted $FILESIZE bytes of MBS content"
    
    # Check if it contains MPEG-TS
    if hexdump -C "$OUTPUT_DIR/mbs_content_raw.bin" | head -5 | grep -q "47.*01.*01"; then
        echo "✓ Detected MPEG Transport Stream content"
        cp "$OUTPUT_DIR/mbs_content_raw.bin" "$OUTPUT_DIR/mbs_content.ts"
        
        echo ""
        echo "MPEG-TS Analysis:"
        if command -v ffprobe &> /dev/null; then
            ffprobe -i "$OUTPUT_DIR/mbs_content.ts" 2>&1 | head -20
        else
            echo "Install ffmpeg for detailed MPEG-TS analysis: sudo apt install ffmpeg"
        fi
    fi
    
    # Try to detect other content types
    file "$OUTPUT_DIR/mbs_content_raw.bin"
    
else
    echo "✗ No content extracted"
fi

echo ""
echo "Extracting individual packets..."

# Extract each GTP packet separately with timestamps
tshark -r "$PCAP_FILE" -Y "gtp and ip.dst==225.1.0.1" \
       -T fields -e frame.time_epoch -e data.data > "$OUTPUT_DIR/mbs_packets.txt"

if [ -s "$OUTPUT_DIR/mbs_packets.txt" ]; then
    PACKET_COUNT=$(wc -l < "$OUTPUT_DIR/mbs_packets.txt")
    echo "✓ Extracted $PACKET_COUNT individual packets with timestamps"
fi

echo ""
echo "Creating playback script..."

cat > "$OUTPUT_DIR/play_mbs.sh" << 'EOF'
#!/bin/bash

# MBS Content Playback Script

CONTENT_FILE="mbs_content_raw.bin"
MULTICAST_IP="225.1.0.1"
MULTICAST_PORT="1234"

if [ ! -f "$CONTENT_FILE" ]; then
    echo "Error: $CONTENT_FILE not found"
    exit 1
fi

echo "Playing MBS content to multicast $MULTICAST_IP:$MULTICAST_PORT"
echo "Listen with: socat UDP4-RECV:$MULTICAST_PORT,ip-add-membership=$MULTICAST_IP:0.0.0.0 STDOUT"
echo ""

# Simple UDP multicast sender
if command -v socat &> /dev/null; then
    echo "Sending content via socat..."
    cat "$CONTENT_FILE" | socat - UDP4-DATAGRAM:$MULTICAST_IP:$MULTICAST_PORT,broadcast
else
    echo "Install socat for multicast playback: sudo apt install socat"
    echo ""
    echo "Alternative: Use python to send multicast"
    python3 << 'PYTHON_EOF'
import socket
import struct

MULTICAST_GROUP = '225.1.0.1'
MULTICAST_PORT = 1234

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)

with open('mbs_content_raw.bin', 'rb') as f:
    data = f.read()
    
# Send in chunks
chunk_size = 1400
for i in range(0, len(data), chunk_size):
    chunk = data[i:i+chunk_size]
    sock.sendto(chunk, (MULTICAST_GROUP, MULTICAST_PORT))
    print(f"Sent chunk {i//chunk_size + 1}: {len(chunk)} bytes")

sock.close()
print("Multicast transmission complete")
PYTHON_EOF
fi
EOF

chmod +x "$OUTPUT_DIR/play_mbs.sh"

echo ""
echo "=============================================="
echo "Extraction Summary"
echo "=============================================="
echo "Files created in $OUTPUT_DIR:"
ls -la "$OUTPUT_DIR/"

echo ""
echo "Next steps:"
echo "1. Play content: cd $OUTPUT_DIR && ./play_mbs.sh"
echo "2. Listen to multicast: socat UDP4-RECV:1234,ip-add-membership=225.1.0.1:0.0.0.0 STDOUT"
echo "3. If MPEG-TS: vlc mbs_content.ts"
echo ""

if [ -f "$OUTPUT_DIR/mbs_content.ts" ]; then
    echo "MPEG-TS detected! You can play with:"
    echo "  vlc $OUTPUT_DIR/mbs_content.ts"
    echo "  ffplay $OUTPUT_DIR/mbs_content.ts"
fi
