#!/usr/bin/env python3
"""
Extract MPEG-TS from New MBS PCAP Format
This script handles the new capture format with proper GTP-U decapsulation
"""

import subprocess
import sys
import os

def extract_new_mbs_content(pcap_file):
    """Extract MPEG-TS content from the new PCAP format"""
    
    print(f"=== Extracting MBS Content from {pcap_file} ===")
    
    # Use tshark to extract the inner UDP payload (after GTP decapsulation)
    cmd = [
        'tshark', '-r', pcap_file,
        '-Y', 'ip.dst == 225.1.0.1 and udp.dstport == 1234',
        '-T', 'fields', '-e', 'data', '-E', 'separator=,'
    ]
    
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        print(f"Error running tshark: {result.stderr}")
        return False
    
    packets = result.stdout.strip().split('\n')
    print(f"Found {len(packets)} UDP packets to multicast address")
    
    # Process each packet to extract MPEG-TS
    all_ts_data = b''
    ts_packet_count = 0
    
    for i, packet_hex in enumerate(packets):
        if not packet_hex:
            continue
            
        # Convert hex to bytes
        packet_data = bytes.fromhex(packet_hex.replace(':', ''))
        
        # Find MPEG-TS sync bytes (0x47) in this packet
        for j in range(len(packet_data) - 188):
            if packet_data[j] == 0x47:
                # Check if this looks like a valid MPEG-TS packet
                if j + 188 <= len(packet_data):
                    ts_packet = packet_data[j:j+188]
                    # Verify it's a valid TS packet (next should also be 0x47 or end of data)
                    if j + 188 >= len(packet_data) or packet_data[j + 188] == 0x47:
                        all_ts_data += ts_packet
                        ts_packet_count += 1
                        
                        # Extract PID for debugging
                        pid = ((ts_packet[1] & 0x1F) << 8) | ts_packet[2]
                        if ts_packet_count <= 10 or ts_packet_count % 100 == 0:
                            print(f"TS packet {ts_packet_count}: PID 0x{pid:04x}")
                        
                        j += 188  # Move to next packet
                        break
    
    print(f"\nExtracted {ts_packet_count} MPEG-TS packets")
    print(f"Total MPEG-TS data: {len(all_ts_data)} bytes")
    
    if ts_packet_count > 0:
        output_file = 'mbs_video_new.ts'
        with open(output_file, 'wb') as f:
            f.write(all_ts_data)
        
        print(f"\nMPEG-TS file created: {output_file}")
        
        # Analyze with ffprobe
        if os.system('which ffprobe > /dev/null 2>&1') == 0:
            print("\n=== FFprobe Analysis ===")
            os.system(f"ffprobe -v quiet -show_streams -show_format '{output_file}'")
        
        print(f"\n✓ Extraction complete!")
        print(f"Play with: vlc {output_file}")
        return True
    else:
        print("\n✗ No MPEG-TS packets found")
        return False

def main():
    if len(sys.argv) != 2:
        print("Usage: python3 extract_new_mbs.py <pcap_file>")
        sys.exit(1)
    
    pcap_file = sys.argv[1]
    if not os.path.exists(pcap_file):
        print(f"Error: PCAP file not found: {pcap_file}")
        sys.exit(1)
    
    extract_new_mbs_content(pcap_file)

if __name__ == "__main__":
    main()
