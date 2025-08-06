#!/bin/bash

# Improved MBS Video Streaming for Amarisoft gNB
# This script provides optimized FFmpeg parameters for 5G MBS streaming

VIDEO_FILE="sample.mp4"
MULTICAST_IP="225.1.0.1"
PORT="1234"
TTL="1"

echo "=== 5G MBS Video Streaming Script ==="
echo "Video file: $VIDEO_FILE"
echo "Multicast: $MULTICAST_IP:$PORT (TTL=$TTL)"

if [ ! -f "$VIDEO_FILE" ]; then
    echo "Error: Video file '$VIDEO_FILE' not found!"
    echo "Please ensure your sample.mp4 file exists in the current directory."
    exit 1
fi

echo ""
echo "Analyzing input video..."
ffprobe -v quiet -show_streams -select_streams v:0 "$VIDEO_FILE" | grep -E "(width|height|r_frame_rate|duration)"

echo ""
echo "Starting optimized MBS streaming..."
echo "Press Ctrl+C to stop streaming"
echo ""

# Optimized FFmpeg command for 5G MBS
ffmpeg -re -stream_loop -1 -i "$VIDEO_FILE" \
    -c:v libx264 \
    -preset medium \
    -profile:v baseline \
    -level 3.1 \
    -pix_fmt yuv420p \
    -r 25 \
    -s 640x480 \
    -b:v 200k \
    -maxrate 250k \
    -bufsize 500k \
    -g 50 \
    -keyint_min 25 \
    -sc_threshold 0 \
    -c:a mp2 \
    -b:a 128k \
    -ar 48000 \
    -ac 2 \
    -f mpegts \
    -mpegts_service_id 1 \
    -mpegts_pmt_start_pid 0x1000 \
    -mpegts_start_pid 0x100 \
    -muxrate 500000 \
    -pcr_period 20 \
    -pat_period 0.1 \
    -sdt_period 0.5 \
    "udp://$MULTICAST_IP:$PORT?ttl=$TTL&pkt_size=1316"
