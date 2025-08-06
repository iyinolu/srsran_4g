#!/bin/bash

# Simple MBS Video Streaming for Testing
# Basic streaming command with essential parameters only

VIDEO_FILE="${1:-sample.mp4}"
MULTICAST_IP="${2:-225.1.0.1}"
PORT="${3:-1234}"

echo "=== Simple MBS Streaming ==="
echo "Usage: $0 [video_file] [multicast_ip] [port]"
echo "Streaming: $VIDEO_FILE -> $MULTICAST_IP:$PORT"
echo ""

if [ ! -f "$VIDEO_FILE" ]; then
    echo "Error: Video file '$VIDEO_FILE' not found!"
    exit 1
fi

echo "Starting simple MBS stream..."
echo "Press Ctrl+C to stop"
echo ""

# Simple, compatible streaming command
ffmpeg -re -stream_loop -1 -i "$VIDEO_FILE" \
    -c:v libx264 -preset ultrafast -profile:v baseline \
    -s 320x240 -r 15 -b:v 150k \
    -c:a mp2 -b:a 96k -ar 48000 \
    -f mpegts \
    -mpegts_service_id 1 \
    -muxrate 300000 \
    "udp://$MULTICAST_IP:$PORT?ttl=1"
