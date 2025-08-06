#!/bin/bash

# 5G MBS Recording Script
# Simplified interface for recording MBS transmissions with USRP

set -e

# Default values
FREQ="3.5e9"           # 3.5 GHz (n78 band center)
SRATE="30.72e6"        # 30.72 MHz sample rate
DURATION="60"          # 60 seconds
GAIN="40"              # 40 dB RX gain
OUTPUT_DIR="./recordings"
PREFIX="mbs_capture"
FORMAT="fc32"
MBS_SERVICE_ID=""
DEVICE_ARGS=""

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

print_help() {
    echo "5G MBS Recording Script"
    echo "======================"
    echo ""
    echo "Usage: $0 [OPTIONS]"
    echo ""
    echo "Options:"
    echo "  -f FREQ         Center frequency (default: 3.5e9)"
    echo "  -s RATE         Sample rate (default: 30.72e6)"  
    echo "  -t SECONDS      Duration in seconds (default: 60)"
    echo "  -g GAIN         RX gain in dB (default: 40)"
    echo "  -o DIR          Output directory (default: ./recordings)"
    echo "  -p PREFIX       Filename prefix (default: mbs_capture)"
    echo "  -m SERVICE_ID   MBS Service ID"
    echo "  -a ARGS         Device arguments"
    echo "  --format FORMAT Output format: fc32, sc16 (default: fc32)"
    echo "  --quick         Quick 30s recording with default settings"
    echo "  --long          Long 300s recording"
    echo "  --compress      Compress output with gzip"
    echo "  -h, --help      Show this help"
    echo ""
    echo "Examples:"
    echo "  $0 --quick                          # Quick 30s recording"
    echo "  $0 -t 120 -m 12345                 # 2 min recording for MBS service 12345"
    echo "  $0 -f 3.6e9 -t 60 --compress       # Record 3.6 GHz for 60s with compression"
}

# Parse command line arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        -f)
            FREQ="$2"
            shift 2
            ;;
        -s)
            SRATE="$2"
            shift 2
            ;;
        -t)
            DURATION="$2"
            shift 2
            ;;
        -g)
            GAIN="$2"
            shift 2
            ;;
        -o)
            OUTPUT_DIR="$2"
            shift 2
            ;;
        -p)
            PREFIX="$2"
            shift 2
            ;;
        -m)
            MBS_SERVICE_ID="$2"
            shift 2
            ;;
        -a)
            DEVICE_ARGS="$2"
            shift 2
            ;;
        --format)
            FORMAT="$2"
            shift 2
            ;;
        --quick)
            DURATION="30"
            shift
            ;;
        --long)
            DURATION="300"
            shift
            ;;
        --compress)
            COMPRESS="true"
            shift
            ;;
        -h|--help)
            print_help
            exit 0
            ;;
        *)
            echo -e "${RED}Unknown option: $1${NC}"
            print_help
            exit 1
            ;;
    esac
done

# Check if mbs_recorder exists
if [[ ! -f "./mbs_recorder" && ! -f "./build/mbs_recorder" ]]; then
    echo -e "${RED}Error: mbs_recorder not found${NC}"
    echo "Please build the project first:"
    echo "  mkdir build && cd build"
    echo "  cmake .. && make"
    exit 1
fi

# Find mbs_recorder binary
if [[ -f "./build/mbs_recorder" ]]; then
    MBS_RECORDER="./build/mbs_recorder"
elif [[ -f "./mbs_recorder" ]]; then
    MBS_RECORDER="./mbs_recorder"
fi

# Create output directory
mkdir -p "$OUTPUT_DIR"

# Generate timestamp
TIMESTAMP=$(date +%Y%m%d_%H%M%S)

# Generate filenames
if [[ -n "$MBS_SERVICE_ID" ]]; then
    OUTPUT_FILE="${OUTPUT_DIR}/${PREFIX}_${TIMESTAMP}_svc${MBS_SERVICE_ID}.dat"
    METADATA_FILE="${OUTPUT_DIR}/${PREFIX}_${TIMESTAMP}_svc${MBS_SERVICE_ID}.json"
else
    OUTPUT_FILE="${OUTPUT_DIR}/${PREFIX}_${TIMESTAMP}.dat"
    METADATA_FILE="${OUTPUT_DIR}/${PREFIX}_${TIMESTAMP}.json"
fi

# Calculate expected file size
SAMPLES_PER_SEC=$(echo "$SRATE" | sed 's/e/*10^/' | bc -l)
if [[ "$FORMAT" == "sc16" ]]; then
    BYTES_PER_SAMPLE=4
else
    BYTES_PER_SAMPLE=8
fi
EXPECTED_SIZE_BYTES=$(echo "$SAMPLES_PER_SEC * $DURATION * $BYTES_PER_SAMPLE" | bc -l)
EXPECTED_SIZE_MB=$(echo "scale=1; $EXPECTED_SIZE_BYTES / 1024 / 1024" | bc -l)

# Print configuration
echo -e "${GREEN}5G MBS Recording Configuration${NC}"
echo "================================"
echo "Center frequency:    $(echo "$FREQ" | sed 's/e9/ MHz/' | sed 's/e6/ MHz/')"
echo "Sample rate:         $(echo "$SRATE" | sed 's/e6/ MHz/')"
echo "Duration:            ${DURATION} seconds"
echo "RX gain:             ${GAIN} dB"
echo "Format:              ${FORMAT}"
echo "Output file:         ${OUTPUT_FILE}"
echo "Metadata file:       ${METADATA_FILE}"
echo "Expected size:       ${EXPECTED_SIZE_MB} MB"
if [[ -n "$MBS_SERVICE_ID" ]]; then
    echo "MBS Service ID:      ${MBS_SERVICE_ID}"
fi
if [[ -n "$DEVICE_ARGS" ]]; then
    echo "Device args:         ${DEVICE_ARGS}"
fi
echo ""

# Check available disk space
AVAILABLE_SPACE_KB=$(df "$OUTPUT_DIR" | tail -1 | awk '{print $4}')
AVAILABLE_SPACE_MB=$(echo "scale=1; $AVAILABLE_SPACE_KB / 1024" | bc -l)
REQUIRED_SPACE_MB=$(echo "scale=1; $EXPECTED_SIZE_MB * 1.1" | bc -l)  # 10% buffer

if (( $(echo "$AVAILABLE_SPACE_MB < $REQUIRED_SPACE_MB" | bc -l) )); then
    echo -e "${RED}Warning: Insufficient disk space${NC}"
    echo "Available: ${AVAILABLE_SPACE_MB} MB"
    echo "Required:  ${REQUIRED_SPACE_MB} MB"
    read -p "Continue anyway? (y/N): " -n 1 -r
    echo
    if [[ ! $REPLY =~ ^[Yy]$ ]]; then
        exit 1
    fi
fi

# Check if USRP is connected
echo -e "${YELLOW}Checking USRP connectivity...${NC}"
if command -v uhd_find_devices >/dev/null 2>&1; then
    if ! uhd_find_devices | grep -q "Device Address"; then
        echo -e "${RED}Warning: No USRP devices found${NC}"
        read -p "Continue anyway? (y/N): " -n 1 -r
        echo
        if [[ ! $REPLY =~ ^[Yy]$ ]]; then
            exit 1
        fi
    else
        echo -e "${GREEN}✓ USRP detected${NC}"
    fi
else
    echo -e "${YELLOW}Warning: uhd_find_devices not found (UHD may not be installed)${NC}"
fi

# Build command
CMD="$MBS_RECORDER -f $FREQ -s $SRATE -t $DURATION -o $OUTPUT_FILE -g $GAIN --format $FORMAT --metadata $METADATA_FILE"

if [[ -n "$MBS_SERVICE_ID" ]]; then
    CMD="$CMD -m $MBS_SERVICE_ID"
fi

if [[ -n "$DEVICE_ARGS" ]]; then
    CMD="$CMD -a \"$DEVICE_ARGS\""
fi

echo -e "${YELLOW}Starting recording...${NC}"
echo "Press Ctrl+C to stop early"
echo ""

# Start recording
eval $CMD

RECORDING_STATUS=$?

if [[ $RECORDING_STATUS -eq 0 ]]; then
    echo ""
    echo -e "${GREEN}✓ Recording completed successfully!${NC}"
    
    # Get actual file size
    if [[ -f "$OUTPUT_FILE" ]]; then
        ACTUAL_SIZE_BYTES=$(stat -c%s "$OUTPUT_FILE")
        ACTUAL_SIZE_MB=$(echo "scale=1; $ACTUAL_SIZE_BYTES / 1024 / 1024" | bc -l)
        echo "File size: ${ACTUAL_SIZE_MB} MB"
        
        # Compress if requested
        if [[ "$COMPRESS" == "true" ]]; then
            echo -e "${YELLOW}Compressing file...${NC}"
            gzip "$OUTPUT_FILE"
            COMPRESSED_SIZE_BYTES=$(stat -c%s "${OUTPUT_FILE}.gz")
            COMPRESSED_SIZE_MB=$(echo "scale=1; $COMPRESSED_SIZE_BYTES / 1024 / 1024" | bc -l)
            COMPRESSION_RATIO=$(echo "scale=1; $COMPRESSED_SIZE_BYTES * 100 / $ACTUAL_SIZE_BYTES" | bc -l)
            echo "Compressed size: ${COMPRESSED_SIZE_MB} MB (${COMPRESSION_RATIO}% of original)"
            OUTPUT_FILE="${OUTPUT_FILE}.gz"
        fi
    fi
    
    echo ""
    echo "Files created:"
    echo "  Data: $OUTPUT_FILE"
    echo "  Metadata: $METADATA_FILE"
    echo ""
    echo "Next steps:"
    echo "  1. Analyze with GNU Radio: gnuradio-companion (load $OUTPUT_FILE)"
    echo "  2. Test with offline UE: ./srsue_mbs --offline-file $OUTPUT_FILE"
    echo "  3. View metadata: cat $METADATA_FILE | jq ."
    
else
    echo -e "${RED}✗ Recording failed with status $RECORDING_STATUS${NC}"
    exit $RECORDING_STATUS
fi
