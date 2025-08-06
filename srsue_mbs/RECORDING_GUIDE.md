# MBS Recording and Offline Testing Guide

## Overview

This guide explains how to use the USRP to record 5G MBS transmissions for offline testing and development. The recording tool captures raw IQ samples that can be played back to the UE for non-over-the-air testing.

## What Gets Recorded

### 1. Raw IQ Data
- **Complex samples**: In-phase (I) and Quadrature (Q) components
- **Sample rate**: Configurable (typically 30.72 MHz for NR)
- **Bit depth**: 32-bit float (fc32) or 16-bit integer (sc16)
- **Bandwidth**: Full captured spectrum around center frequency

### 2. Recording Formats

#### Complex Float (fc32) - Default
```
Each sample: 8 bytes (4 bytes I + 4 bytes Q)
Data rate: Sample_rate × 8 bytes/sample
Example: 30.72 MHz → 245.76 MB/s
```

#### Complex Short (sc16) - Compressed
```
Each sample: 4 bytes (2 bytes I + 2 bytes Q) 
Data rate: Sample_rate × 4 bytes/sample
Example: 30.72 MHz → 122.88 MB/s
```

### 3. Metadata (JSON)
```json
{
  "recording_info": {
    "timestamp": "2025-08-06_14-30-00",
    "duration_seconds": 60.0,
    "sample_count": 1843200000
  },
  "rf_config": {
    "center_frequency_hz": 3500000000,
    "sample_rate_hz": 30720000,
    "rx_gain_db": 40.0,
    "band": 78,
    "arfcn": 632000
  },
  "signal_analysis": {
    "avg_power_dbm": -45.2,
    "peak_power_dbm": -20.1,
    "snr_estimate_db": 25.0
  },
  "mbs_info": {
    "service_id": 12345
  },
  "file_info": {
    "filename": "mbs_capture.dat",
    "format": "complex_float32",
    "size_bytes": 14745600000
  }
}
```

## Recording Process

### 1. Build the Tools
```bash
cd /home/paul/srsRAN_4G/srsue_mbs
mkdir build && cd build
cmake ..
make
```

### 2. Basic Recording Command
```bash
# Record 30 seconds at 3.5 GHz
./mbs_recorder -f 3.5e9 -s 30.72e6 -t 30 -o mbs_capture.dat
```

### 3. Advanced Recording with Metadata
```bash
# Record with full metadata and specific MBS service
./mbs_recorder \
  -f 3.5e9 \
  -s 30.72e6 \
  -t 60 \
  -o mbs_capture_20250806.dat \
  --metadata mbs_capture_20250806.json \
  -m 12345 \
  -g 45 \
  --format fc32
```

### 4. USRP-Specific Recording
```bash
# For USRP B210 with optimal settings
./mbs_recorder \
  -f 3.5e9 \
  -s 30.72e6 \
  -t 120 \
  -o mbs_b210_capture.dat \
  -a "master_clock_rate=30.72e6,recv_frame_size=8192" \
  --metadata mbs_b210_capture.json \
  --agc
```

## What the Recording Contains

### 1. Complete RF Spectrum
- **Center frequency ± (sample_rate/2)**
- Example: 3.5 GHz ± 15.36 MHz = 3.484-3.516 GHz
- Includes all signals in that bandwidth:
  - 5G NR signals (PSS, SSS, PBCH, PDCCH, PDSCH)
  - MBS multicast transmissions
  - Control channels and data channels
  - Interference and noise

### 2. Time-Domain Information
- **Continuous samples** over recording duration
- **Subframe structure** (1ms subframes for NR)
- **Slot timing** (14 symbols per slot)
- **Frame timing** (10ms frames)

### 3. MBS-Specific Content
When recording MBS transmissions, you capture:
- **SIB13**: MBS configuration information
- **G-RNTI PDCCH**: Control information for MBS
- **MBS PDSCH**: Actual multicast data
- **Synchronization signals**: For cell timing

## Offline Testing Process

### 1. UE Offline Mode (Future Enhancement)
```bash
# Play back recorded file to UE
./srsue_mbs --offline-file mbs_capture.dat --metadata mbs_capture.json ue_mbs.conf
```

### 2. Analysis Tools Integration
The recorded files can be used with:
- **GNU Radio**: Load .dat files for signal analysis
- **MATLAB**: Import complex samples for processing
- **Python**: Use numpy to analyze signals
- **Custom tools**: Build specific MBS analyzers

### 3. File Conversion Examples

#### Convert to GNU Radio format
```bash
# fc32 is already compatible with GNU Radio
cp mbs_capture.dat mbs_capture.fc32
```

#### Convert to MATLAB
```matlab
% Load complex samples
fid = fopen('mbs_capture.dat', 'rb');
samples = fread(fid, [2, inf], 'float32');
fclose(fid);

% Convert to complex
signal = complex(samples(1,:), samples(2,:));

% Analyze
fs = 30.72e6;  % Sample rate
t = (0:length(signal)-1) / fs;
```

#### Python Analysis
```python
import numpy as np
import json

# Load samples
samples = np.fromfile('mbs_capture.dat', dtype=np.complex64)

# Load metadata
with open('mbs_capture.json', 'r') as f:
    metadata = json.load(f)

sample_rate = metadata['rf_config']['sample_rate_hz']
center_freq = metadata['rf_config']['center_frequency_hz']

# Analyze spectrum
from scipy import signal
f, Pxx = signal.welch(samples, sample_rate, nperseg=1024)
```

## File Size Calculations

### Recording Duration vs File Size

| Duration | Sample Rate | Format | File Size |
|----------|-------------|---------|-----------|
| 30s      | 30.72 MHz   | fc32    | 7.37 GB   |
| 30s      | 30.72 MHz   | sc16    | 3.69 GB   |
| 60s      | 30.72 MHz   | fc32    | 14.7 GB   |
| 300s     | 30.72 MHz   | sc16    | 18.4 GB   |

### Storage Recommendations
- **Development**: Use sc16 format to save space
- **Research**: Use fc32 for maximum fidelity
- **Compression**: Consider using zip compression (typically 20-30% reduction)

## Use Cases

### 1. Algorithm Development
- Record MBS transmissions once
- Test different decoding algorithms offline
- Compare performance without RF variations

### 2. Debugging
- Capture problematic scenarios
- Replay exact same conditions repeatedly
- Analyze with external tools

### 3. Regression Testing
- Create test vector library
- Verify UE behavior consistency
- Automated testing with known signals

### 4. Signal Analysis
- Measure signal quality parameters
- Analyze interference scenarios
- Study MBS transmission patterns

## Advanced Features

### 1. Triggered Recording
```bash
# Start recording when signal detected
./mbs_recorder -f 3.5e9 -s 30.72e6 -t 60 -o triggered.dat --trigger-level -50
```

### 2. Multi-Band Recording
```bash
# Record multiple bands sequentially
for band in 3500000000 3600000000 3700000000; do
  ./mbs_recorder -f $band -s 30.72e6 -t 30 -o "capture_${band}.dat"
done
```

### 3. Real-Time Analysis
The recorder can be extended to perform real-time analysis:
- Power measurements
- Spectrum monitoring
- Signal detection
- Quality metrics

## Integration with Existing Tools

### 1. srsRAN Integration
The recorded files can be integrated with srsRAN for:
- PHY layer testing
- Protocol stack validation
- Performance benchmarking

### 2. External Tools
- **Wireshark**: For protocol analysis (with PCAP output)
- **MATLAB LTE Toolbox**: For signal analysis
- **GNU Radio**: For signal processing
- **Python SciPy**: For custom analysis

This recording approach provides a complete solution for offline MBS testing and development, capturing all the necessary RF information for comprehensive analysis and testing.
