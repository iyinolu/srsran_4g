# srsue_mbs - 5G MBS UE Implementation

## Overview

This folder contains a 3GPP Release 17 compliant 5G MBS (Multicast Broadcast Services) UE implementation. It provides basic UE reception and decoding capabilities for 5G MBS transmissions.

## Features

- **3GPP Release 17 Compliance**: Implements 5G MBS according to the latest 3GPP specifications
- **Complete Protocol Stack**: Includes PHY, MAC, RRC layers optimized for MBS reception
- **USRP Support**: Compatible with USRP hardware for RF reception
- **MBS Session Management**: Supports multiple simultaneous MBS sessions
- **System Information Handling**: Automatic SIB13 processing for MBS configuration
- **Multicast Output**: Forwards decoded MBS data to multicast endpoints

## Architecture

```
┌─────────────────┐    ┌─────────────────┐    ┌─────────────────┐
│   Application   │    │   Configuration │    │    Logging      │
│     Layer       │    │     Manager     │    │   & Metrics     │
└─────────────────┘    └─────────────────┘    └─────────────────┘
┌─────────────────┐    ┌─────────────────┐    ┌─────────────────┐
│   RRC MBS       │    │    MAC MBS      │    │    PHY MBS      │
│  (rrc_mbs.h)    │    │  (mac_mbs.h)    │    │  (phy_mbs.h)    │
└─────────────────┘    └─────────────────┘    └─────────────────┘
┌─────────────────────────────────────────────────────────────────┐
│                      Radio Interface                             │
│                        (USRP)                                   │
└─────────────────────────────────────────────────────────────────┘
```

## Components

### 1. Main Application (`ue_mbs.h`, `ue_mbs.cc`)
- Main UE class that coordinates all components
- Handles initialization, configuration, and main execution loop
- Provides high-level MBS session management

### 2. RRC MBS (`rrc_mbs.h`, `rrc_mbs.cc`)
- Manages RRC layer for MBS sessions
- Handles SIB13 processing and MBS session configuration
- Implements cell search and selection procedures

### 3. MAC MBS (`mac_mbs.h`, `mac_mbs.cc`)
- Processes MBS multicast traffic
- Handles G-RNTI based reception
- Manages MAC Control Elements for MBS sessions

### 4. PHY MBS (`phy_mbs.h`, `phy_mbs.cc`)
- Physical layer processing for 5G NR MBS
- PDCCH monitoring for MBS DCI
- PDSCH decoding for MBS transport blocks

## Configuration

The UE is configured through the `ue_mbs.conf.example` file:

```ini
[rf]
dl_earfcn = 632000      # n78 band center (3.5 GHz)
rx_gain = 40
device_name = auto

[mbs]
service_id = 12345      # Target MBS Service ID
multicast_ip = 239.1.1.1
multicast_port = 4321

[nr]
band = 78              # 3.3-3.8 GHz band
srate = 30.72e6        # 30.72 MHz sample rate
```

## Usage

### Basic Usage
```bash
./srsue_mbs ue_mbs.conf
```

### Command Line Options
```bash
./srsue_mbs -s 12345 -a 239.1.1.1 -p 4321 ue_mbs.conf
```

Options:
- `-s, --service-id`: MBS Service ID to receive
- `-a, --address`: Multicast IP address for output
- `-p, --port`: Multicast port for output
- `-f, --arfcn`: DL ARFCN
- `-b, --band`: NR Band

## Build Instructions

1. Ensure srsRAN_4G is properly built and installed
2. Navigate to the srsue_mbs directory
3. Create a build directory and run CMake:

```bash
mkdir build
cd build
cmake ..
make
```

## Hardware Requirements

### Supported USRP Models
- USRP B210
- USRP N210
- USRP X310
- Other UHD-compatible SDRs

### RF Requirements
- Frequency: 3.3-3.8 GHz (n78 band)
- Bandwidth: Up to 100 MHz
- Sample Rate: 30.72 MHz (configurable)

## MBS Session Flow

1. **Initialization**: Configure radio and protocol stack
2. **Cell Search**: Find and select serving cell
3. **System Information**: Read SIB1 and SIB13 for MBS configuration
4. **Session Setup**: Configure target MBS sessions
5. **Data Reception**: Decode and forward MBS data

## Key Features

### G-RNTI Support
- Monitors PDCCH for MBS-specific DCI formats
- Supports G-RNTI range for MBS sessions (0xFFF4-0xFFFE)

### SIB13 Processing
- Automatic acquisition and parsing of SIB13
- Extracts MBS session configuration
- Configures lower layers for MBS reception

### Multicast Output
- Forwards decoded MBS data to multicast endpoints
- Supports UDP multicast for data distribution
- Configurable IP address and port

## Logging and Metrics

### Logging Levels
- `debug`: Detailed protocol messages
- `info`: General status information
- `warning`: Non-critical issues
- `error`: Critical errors

### Metrics
- MBS session status
- PDSCH decoding statistics
- Data throughput measurements
- RF signal quality indicators

## Limitations

This is a basic implementation suitable for:
- Research and development
- Protocol testing
- Educational purposes

For production use, additional features may be required:
- Enhanced error handling
- Performance optimizations
- Additional 3GPP features
- Security implementations

## License

This implementation follows the same license as srsRAN_4G (GNU Affero General Public License v3.0).

## Support

For issues and questions:
1. Check the srsRAN documentation
2. Review the 3GPP Release 17 specifications
3. Consult the srsRAN community forums

## References

- 3GPP TS 38.331: Radio Resource Control (RRC) protocol specification
- 3GPP TS 38.321: Medium Access Control (MAC) protocol specification
- 3GPP TS 38.211: Physical channels and modulation
- 3GPP TS 23.247: Multicast Broadcast Services (MBS) architecture
