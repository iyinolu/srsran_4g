#!/bin/bash

# Proper MPEG-TS Extractor for MBS Content
# This script extracts valid MPEG-TS packets from the MBS data

INPUT_FILE="/tmp/mbs_extracted/mbs_content_raw.bin"
OUTPUT_FILE="/tmp/mbs_extracted/mbs_video_clean.ts"

if [ ! -f "$INPUT_FILE" ]; then
    echo "Error: Input file $INPUT_FILE not found"
    exit 1
fi

echo "Extracting MPEG-TS packets from MBS content..."
echo "Input file: $INPUT_FILE"
echo "Output file: $OUTPUT_FILE"

# Find all MPEG-TS sync bytes (0x47) and extract 188-byte packets
python3 << 'EOF'
import sys

def extract_mpeg_ts(input_file, output_file):
    with open(input_file, 'rb') as f:
        data = f.read()
    
    ts_packets = []
    i = 0
    
    while i < len(data) - 188:
        # Look for MPEG-TS sync byte (0x47)
        if data[i] == 0x47:
            # Check if this could be a valid TS packet
            # MPEG-TS packets are 188 bytes, next sync should be at i+188
            if i + 188 < len(data) and data[i + 188] == 0x47:
                # Extract the 188-byte packet
                packet = data[i:i+188]
                ts_packets.append(packet)
                print(f"Found TS packet at offset {i}, PID: {((packet[1] & 0x1F) << 8) | packet[2]}")
                i += 188
            else:
                i += 1
        else:
            i += 1
    
    print(f"Extracted {len(ts_packets)} MPEG-TS packets")
    
    if ts_packets:
        with open(output_file, 'wb') as f:
            for packet in ts_packets:
                f.write(packet)
        print(f"Written clean MPEG-TS file: {output_file}")
        return True
    else:
        print("No valid MPEG-TS packets found")
        return False

# Run extraction
if extract_mpeg_ts("/tmp/mbs_extracted/mbs_content_raw.bin", "/tmp/mbs_extracted/mbs_video_clean.ts"):
    print("MPEG-TS extraction successful!")
else:
    print("MPEG-TS extraction failed!")
EOF

if [ -f "$OUTPUT_FILE" ]; then
    echo ""
    echo "File created successfully:"
    ls -la "$OUTPUT_FILE"
    
    echo ""
    echo "Analyzing extracted MPEG-TS..."
    file "$OUTPUT_FILE"
    
    if command -v ffprobe &> /dev/null; then
        echo ""
        echo "FFprobe analysis:"
        ffprobe -i "$OUTPUT_FILE" 2>&1 | head -15
    fi
    
    echo ""
    echo "You can now play the video with:"
    echo "  vlc $OUTPUT_FILE"
    echo "  ffplay $OUTPUT_FILE"
    echo "  mpv $OUTPUT_FILE"
else
    echo "Failed to create clean MPEG-TS file"
fi
