#!/usr/bin/env python3
"""
MPEG-TS Video Extractor for MBS Content
Extracts clean MPEG Transport Stream packets from GTP-U encapsulated MBS content
"""

import sys
import os
from pathlib import Path

def extract_ts_packets(input_file, output_file):
    """Extract MPEG-TS packets from mixed binary data"""
    
    with open(input_file, 'rb') as f:
        data = f.read()
    
    print(f"Processing {len(data)} bytes from {input_file}")
    
    ts_packets = []
    i = 0
    
    # Look for MPEG-TS sync bytes (0x47) followed by valid packet structure
    while i < len(data) - 188:
        if data[i] == 0x47:
            # Check if next packet also starts with sync byte
            if i + 188 < len(data) and data[i + 188] == 0x47:
                packet = data[i:i+188]
                ts_packets.append(packet)
                
                # Extract PID for debugging
                pid = ((packet[1] & 0x1F) << 8) | packet[2]
                if len(ts_packets) <= 10 or len(ts_packets) % 100 == 0:
                    print(f"Packet {len(ts_packets):4d}: offset {i:6d}, PID 0x{pid:04x}")
                
                i += 188
            else:
                i += 1
        else:
            i += 1
    
    print(f"\nFound {len(ts_packets)} MPEG-TS packets")
    
    if ts_packets:
        with open(output_file, 'wb') as f:
            for packet in ts_packets:
                f.write(packet)
        
        file_size = len(ts_packets) * 188
        print(f"Clean MPEG-TS file created: {output_file}")
        print(f"File size: {file_size} bytes ({file_size/1024:.1f} KB)")
        return True
    else:
        print("No MPEG-TS packets found!")
        return False

def analyze_ts_file(ts_file):
    """Analyze the extracted TS file with ffprobe"""
    
    if not os.path.exists(ts_file):
        print(f"File not found: {ts_file}")
        return
    
    print(f"\n=== Analyzing {ts_file} ===")
    os.system(f"ffprobe -v quiet -show_format -show_streams '{ts_file}' 2>/dev/null || echo 'ffprobe analysis failed'")

def main():
    if len(sys.argv) != 3:
        print("Usage: python3 extract_ts_video.py <input_raw_file> <output_ts_file>")
        print("Example: python3 extract_ts_video.py /tmp/mbs_extracted/mbs_content_raw.bin /tmp/mbs_extracted/clean_video.ts")
        sys.exit(1)
    
    input_file = sys.argv[1]
    output_file = sys.argv[2]
    
    if not os.path.exists(input_file):
        print(f"Input file not found: {input_file}")
        sys.exit(1)
    
    # Create output directory if needed
    Path(output_file).parent.mkdir(parents=True, exist_ok=True)
    
    print("=== MBS MPEG-TS Video Extractor ===")
    
    if extract_ts_packets(input_file, output_file):
        analyze_ts_file(output_file)
        print(f"\n✓ Video extraction complete!")
        print(f"Play with: vlc '{output_file}' or ffplay '{output_file}'")
    else:
        print("✗ Extraction failed")
        sys.exit(1)

if __name__ == "__main__":
    main()
