/**
 * Copyright 2013-2023 Software Radio Systems Limited
 *
 * This file is part of srsRAN.
 *
 * srsRAN is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as
 * published by the Free Software Foundation, either version 3 of
 * the License, or (at your option) any later version.
 *
 * srsRAN is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Affero General Public License for more details.
 *
 * A copy of the GNU Affero General Public License can be found in
 * the LICENSE file in the top-level directory of this distribution
 * and at http://www.gnu.org/licenses/.
 *
 */

#include "ue_mbs.h"
#include "srsran/common/config_file.h"
#include "srsran/common/crash_handler.h"
#include "srsran/common/signal_handler.h"
#include "srsran/version.h"

#include <iostream>
#include <signal.h>
#include <unistd.h>

using namespace srsue_mbs;

namespace {
static std::unique_ptr<ue_mbs> ue_mbs_instance = nullptr;
static bool                    running         = true;

void signal_handler(int sig)
{
  switch (sig) {
    case SIGINT:
    case SIGTERM:
      running = false;
      if (ue_mbs_instance) {
        ue_mbs_instance->stop();
      }
      break;
    default:
      break;
  }
}
} // namespace

void print_usage()
{
  std::cout << "Usage: srsue_mbs [OPTIONS] config_file" << std::endl;
  std::cout << std::endl;
  std::cout << "5G MBS UE - 3GPP Release 17 Implementation" << std::endl;
  std::cout << std::endl;
  std::cout << "Options:" << std::endl;
  std::cout << "  -h, --help           Show this help message" << std::endl;
  std::cout << "  -v, --version        Show version information" << std::endl;
  std::cout << "  -s, --service-id     MBS Service ID to receive" << std::endl;
  std::cout << "  -p, --port           Multicast port" << std::endl;
  std::cout << "  -a, --address        Multicast IP address" << std::endl;
  std::cout << "  -f, --arfcn          DL ARFCN" << std::endl;
  std::cout << "  -b, --band           NR Band" << std::endl;
  std::cout << std::endl;
  std::cout << "Example:" << std::endl;
  std::cout << "  srsue_mbs -s 12345 -a 239.1.1.1 -p 4321 ue_mbs.conf" << std::endl;
}

void print_version()
{
  std::cout << "srsue_mbs version " << SRSRAN_VERSION_STRING << std::endl;
  std::cout << "3GPP Release 17 5G MBS UE Implementation" << std::endl;
  std::cout << "Built on " << __DATE__ << " at " << __TIME__ << std::endl;
}

int parse_config_file(const std::string& filename, ue_mbs_args_t& args)
{
  srsran::config_file config(filename);
  
  if (!config.exists()) {
    std::cerr << "Error: Configuration file '" << filename << "' not found" << std::endl;
    return SRSRAN_ERROR;
  }
  
  // RF Configuration
  config.parse_section("rf", [&](const std::string& key, const std::string& value) {
    if (key == "dl_earfcn") {
      args.dl_arfcn = std::stoul(value);
    } else if (key == "freq_offset") {
      args.rf.freq_offset = std::stod(value);
    } else if (key == "tx_gain") {
      args.rf.tx_gain = std::stod(value);
    } else if (key == "rx_gain") {
      args.rf.rx_gain = std::stod(value);
    } else if (key == "device_name") {
      args.rf.device_name = value;
    } else if (key == "device_args") {
      args.rf.device_args = value;
    } else if (key == "nof_antennas") {
      args.nof_antennas = std::stoul(value);
    }
  });
  
  // NR Configuration
  config.parse_section("nr", [&](const std::string& key, const std::string& value) {
    if (key == "band") {
      args.band = std::stoul(value);
    } else if (key == "srate") {
      args.srate_hz = std::stod(value);
    }
  });
  
  // MBS Configuration
  config.parse_section("mbs", [&](const std::string& key, const std::string& value) {
    if (key == "service_id") {
      args.mbs_service_id = std::stoul(value);
    } else if (key == "session_id") {
      args.mbs_session_id = std::stoul(value);
    } else if (key == "multicast_ip") {
      args.mbs_ip_multicast = value;
    } else if (key == "multicast_port") {
      args.mbs_port = std::stoul(value);
    }
  });
  
  // PHY Configuration
  config.parse_section("phy", [&](const std::string& key, const std::string& value) {
    if (key == "nof_phy_threads") {
      args.phy.nof_phy_threads = std::stoul(value);
    } else if (key == "equalizer_mode") {
      args.phy.equalizer_mode = value;
    } else if (key == "snr_ema_coeff") {
      args.phy.snr_ema_coeff = std::stof(value);
    }
  });
  
  // Logging Configuration
  config.parse_section("log", [&](const std::string& key, const std::string& value) {
    if (key == "level") {
      args.log_level = value;
    } else if (key == "filename") {
      args.log_filename = value;
    }
  });
  
  // PCAP Configuration
  config.parse_section("pcap", [&](const std::string& key, const std::string& value) {
    if (key == "enable") {
      args.enable_pcap = (value == "true" || value == "1");
    } else if (key == "filename") {
      args.pcap_filename = value;
    }
  });
  
  return SRSRAN_SUCCESS;
}

int main(int argc, char* argv[])
{
  // Install signal handlers
  signal(SIGINT, signal_handler);
  signal(SIGTERM, signal_handler);
  
  // Install crash handler
  srsran_debug_handle_crash(argc, argv);
  
  ue_mbs_args_t args = {};
  
  // Default configuration
  args.log_level = "info";
  args.log_filename = "/tmp/ue_mbs.log";
  args.pcap_filename = "/tmp/ue_mbs.pcap";
  args.enable_pcap = false;
  args.mbs_service_id = 0;
  args.mbs_session_id = 0;
  args.mbs_port = 4321;
  args.dl_arfcn = 632000;  // n78 band center
  args.band = 78;
  args.srate_hz = 30.72e6;
  args.nof_antennas = 1;
  
  // Parse command line arguments
  int opt;
  std::string config_filename;
  
  while ((opt = getopt(argc, argv, "hvs:p:a:f:b:")) != -1) {
    switch (opt) {
      case 'h':
        print_usage();
        return 0;
      case 'v':
        print_version();
        return 0;
      case 's':
        args.mbs_service_id = std::stoul(optarg);
        break;
      case 'p':
        args.mbs_port = std::stoul(optarg);
        break;
      case 'a':
        args.mbs_ip_multicast = optarg;
        break;
      case 'f':
        args.dl_arfcn = std::stoul(optarg);
        break;
      case 'b':
        args.band = std::stoul(optarg);
        break;
      default:
        std::cerr << "Unknown option: " << (char)opt << std::endl;
        print_usage();
        return 1;
    }
  }
  
  // Check for configuration file
  if (optind < argc) {
    config_filename = argv[optind];
  } else {
    config_filename = "ue_mbs.conf";
  }
  
  std::cout << "5G MBS UE - 3GPP Release 17" << std::endl;
  std::cout << "Using configuration file: " << config_filename << std::endl;
  
  // Parse configuration file
  if (parse_config_file(config_filename, args) != SRSRAN_SUCCESS) {
    std::cerr << "Failed to parse configuration file" << std::endl;
    return 1;
  }
  
  // Validate configuration
  if (args.mbs_service_id == 0) {
    std::cerr << "Error: MBS Service ID must be specified" << std::endl;
    return 1;
  }
  
  std::cout << "MBS Service ID: " << args.mbs_service_id << std::endl;
  std::cout << "DL ARFCN: " << args.dl_arfcn << std::endl;
  std::cout << "Band: " << args.band << std::endl;
  
  if (!args.mbs_ip_multicast.empty()) {
    std::cout << "Multicast output: " << args.mbs_ip_multicast << ":" << args.mbs_port << std::endl;
  }
  
  // Create and initialize UE
  try {
    ue_mbs_instance = std::make_unique<ue_mbs>();
    
    if (ue_mbs_instance->init(args) != SRSRAN_SUCCESS) {
      std::cerr << "Failed to initialize 5G MBS UE" << std::endl;
      return 1;
    }
    
    std::cout << "5G MBS UE initialized successfully" << std::endl;
    std::cout << "Starting MBS reception..." << std::endl;
    
    // Run MBS reception
    ue_mbs_instance->run_mbs();
    
  } catch (const std::exception& e) {
    std::cerr << "Exception: " << e.what() << std::endl;
    return 1;
  }
  
  std::cout << "5G MBS UE stopped" << std::endl;
  return 0;
}
