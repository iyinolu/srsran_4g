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

#include "../hdr/mbs_recorder.h"
#include "srsran/common/crash_handler.h"
#include "srsran/common/signal_handler.h"
#include "srsran/version.h"
#include "srslog/srslog.h"

#include <iostream>
#include <getopt.h>
#include <signal.h>
#include <unistd.h>

using namespace srsue_mbs;

namespace {
static std::unique_ptr<mbs_recorder> recorder_instance = nullptr;
static bool                          running = true;

void signal_handler(int sig)
{
  switch (sig) {
    case SIGINT:
    case SIGTERM:
      running = false;
      if (recorder_instance && recorder_instance->is_recording()) {
        recorder_instance->stop_recording();
      }
      break;
    default:
      break;
  }
}
} // namespace

void print_usage()
{
  std::cout << "Usage: mbs_recorder [OPTIONS]" << std::endl;
  std::cout << std::endl;
  std::cout << "5G MBS RF Recorder - Capture MBS transmissions for offline analysis" << std::endl;
  std::cout << std::endl;
  std::cout << "Required Options:" << std::endl;
  std::cout << "  -f, --freq FREQ      Center frequency in Hz (e.g., 3.5e9 for 3.5 GHz)" << std::endl;
  std::cout << "  -s, --srate RATE     Sample rate in Hz (e.g., 30.72e6 for 30.72 MHz)" << std::endl;
  std::cout << "  -t, --time SECONDS   Recording duration in seconds" << std::endl;
  std::cout << "  -o, --output FILE    Output filename" << std::endl;
  std::cout << std::endl;
  std::cout << "Optional Parameters:" << std::endl;
  std::cout << "  -g, --gain GAIN      RX gain in dB (default: 40)" << std::endl;
  std::cout << "  -a, --args ARGS      Device arguments" << std::endl;
  std::cout << "  -n, --nant NUM       Number of antennas (default: 1)" << std::endl;
  std::cout << "  -b, --band BAND      NR band number (default: 78)" << std::endl;
  std::cout << "  -c, --arfcn ARFCN    ARFCN (default: 632000)" << std::endl;
  std::cout << "  -m, --mbs-id ID      MBS Service ID (default: 0)" << std::endl;
  std::cout << "  --format FORMAT      Output format: fc32, sc16, matlab (default: fc32)" << std::endl;
  std::cout << "  --agc                Enable automatic gain control" << std::endl;
  std::cout << "  --metadata FILE      Metadata output file (JSON)" << std::endl;
  std::cout << "  -v, --verbose        Enable verbose logging" << std::endl;
  std::cout << "  -h, --help           Show this help message" << std::endl;
  std::cout << std::endl;
  std::cout << "Examples:" << std::endl;
  std::cout << "  # Record 30 seconds at 3.5 GHz, 30.72 MHz sample rate:" << std::endl;
  std::cout << "  mbs_recorder -f 3.5e9 -s 30.72e6 -t 30 -o mbs_capture.dat" << std::endl;
  std::cout << std::endl;
  std::cout << "  # Record with metadata and specific MBS service:" << std::endl;
  std::cout << "  mbs_recorder -f 3.5e9 -s 30.72e6 -t 60 -o mbs_capture.dat \\" << std::endl;
  std::cout << "               --metadata mbs_capture.json -m 12345" << std::endl;
  std::cout << std::endl;
  std::cout << "  # Record with USRP B210 specific settings:" << std::endl;
  std::cout << "  mbs_recorder -f 3.5e9 -s 30.72e6 -t 30 -o mbs_capture.dat \\" << std::endl;
  std::cout << "               -a \"master_clock_rate=30.72e6\"" << std::endl;
}

void print_version()
{
  std::cout << "mbs_recorder version " << SRSRAN_VERSION_STRING << std::endl;
  std::cout << "5G MBS RF Recording Tool" << std::endl;
  std::cout << "Built on " << __DATE__ << " at " << __TIME__ << std::endl;
}

int main(int argc, char* argv[])
{
  // Install signal handlers
  signal(SIGINT, signal_handler);
  signal(SIGTERM, signal_handler);
  
  // Install crash handler
  srsran_debug_handle_crash(argc, argv);
  
  // Initialize logging
  srslog::init();
  auto& logger = srslog::fetch_basic_logger("MBS_RECORDER");
  logger.set_level(srslog::basic_levels::info);
  
  // Default configuration
  mbs_recorder_cfg_t cfg = {};
  cfg.center_freq_hz = 0;              // Required
  cfg.sample_rate_hz = 0;              // Required
  cfg.record_duration_s = 0;           // Required
  cfg.rx_gain_db = 40.0;
  cfg.device_args = "";
  cfg.nof_antennas = 1;
  cfg.band = 78;
  cfg.arfcn = 632000;
  cfg.mbs_service_id = 0;
  cfg.enable_agc = false;
  cfg.format = mbs_recorder_cfg_t::FORMAT_COMPLEX_FLOAT;
  
  // Parse command line arguments
  static struct option long_options[] = {
    {"freq",     required_argument, 0, 'f'},
    {"srate",    required_argument, 0, 's'},
    {"time",     required_argument, 0, 't'},
    {"output",   required_argument, 0, 'o'},
    {"gain",     required_argument, 0, 'g'},
    {"args",     required_argument, 0, 'a'},
    {"nant",     required_argument, 0, 'n'},
    {"band",     required_argument, 0, 'b'},
    {"arfcn",    required_argument, 0, 'c'},
    {"mbs-id",   required_argument, 0, 'm'},
    {"format",   required_argument, 0, 1000},
    {"agc",      no_argument,       0, 1001},
    {"metadata", required_argument, 0, 1002},
    {"verbose",  no_argument,       0, 'v'},
    {"help",     no_argument,       0, 'h'},
    {"version",  no_argument,       0, 1003},
    {0, 0, 0, 0}
  };
  
  int opt;
  int option_index = 0;
  
  while ((opt = getopt_long(argc, argv, "f:s:t:o:g:a:n:b:c:m:vh", long_options, &option_index)) != -1) {
    switch (opt) {
      case 'f':
        cfg.center_freq_hz = std::stod(optarg);
        break;
      case 's':
        cfg.sample_rate_hz = std::stod(optarg);
        break;
      case 't':
        cfg.record_duration_s = std::stoul(optarg);
        break;
      case 'o':
        cfg.output_file = optarg;
        break;
      case 'g':
        cfg.rx_gain_db = std::stod(optarg);
        break;
      case 'a':
        cfg.device_args = optarg;
        break;
      case 'n':
        cfg.nof_antennas = std::stoul(optarg);
        break;
      case 'b':
        cfg.band = std::stoul(optarg);
        break;
      case 'c':
        cfg.arfcn = std::stoul(optarg);
        break;
      case 'm':
        cfg.mbs_service_id = std::stoul(optarg);
        break;
      case 1000: // format
        if (std::string(optarg) == "fc32") {
          cfg.format = mbs_recorder_cfg_t::FORMAT_COMPLEX_FLOAT;
        } else if (std::string(optarg) == "sc16") {
          cfg.format = mbs_recorder_cfg_t::FORMAT_COMPLEX_SHORT;
        } else if (std::string(optarg) == "matlab") {
          cfg.format = mbs_recorder_cfg_t::FORMAT_MATLAB;
        } else {
          std::cerr << "Invalid format: " << optarg << std::endl;
          return 1;
        }
        break;
      case 1001: // agc
        cfg.enable_agc = true;
        break;
      case 1002: // metadata
        cfg.metadata_file = optarg;
        break;
      case 'v':
        logger.set_level(srslog::basic_levels::debug);
        break;
      case 'h':
        print_usage();
        return 0;
      case 1003: // version
        print_version();
        return 0;
      default:
        std::cerr << "Unknown option" << std::endl;
        print_usage();
        return 1;
    }
  }
  
  // Validate required parameters
  if (cfg.center_freq_hz == 0) {
    std::cerr << "Error: Center frequency (-f) is required" << std::endl;
    return 1;
  }
  
  if (cfg.sample_rate_hz == 0) {
    std::cerr << "Error: Sample rate (-s) is required" << std::endl;
    return 1;
  }
  
  if (cfg.record_duration_s == 0) {
    std::cerr << "Error: Recording duration (-t) is required" << std::endl;
    return 1;
  }
  
  if (cfg.output_file.empty()) {
    std::cerr << "Error: Output file (-o) is required" << std::endl;
    return 1;
  }
  
  // Print configuration
  std::cout << "5G MBS RF Recorder" << std::endl;
  std::cout << "==================" << std::endl;
  std::cout << "Center frequency: " << cfg.center_freq_hz / 1e6 << " MHz" << std::endl;
  std::cout << "Sample rate: " << cfg.sample_rate_hz / 1e6 << " MHz" << std::endl;
  std::cout << "RX gain: " << cfg.rx_gain_db << " dB" << std::endl;
  std::cout << "Duration: " << cfg.record_duration_s << " seconds" << std::endl;
  std::cout << "Output file: " << cfg.output_file << std::endl;
  std::cout << "Band: n" << cfg.band << std::endl;
  std::cout << "ARFCN: " << cfg.arfcn << std::endl;
  
  if (cfg.mbs_service_id > 0) {
    std::cout << "MBS Service ID: " << cfg.mbs_service_id << std::endl;
  }
  
  if (!cfg.metadata_file.empty()) {
    std::cout << "Metadata file: " << cfg.metadata_file << std::endl;
  }
  
  double file_size_mb = (cfg.sample_rate_hz * cfg.record_duration_s * 8) / (1024.0 * 1024.0);
  std::cout << "Expected file size: " << std::fixed << std::setprecision(1) << file_size_mb << " MB" << std::endl;
  std::cout << std::endl;
  
  // Create and initialize recorder
  try {
    recorder_instance = std::make_unique<mbs_recorder>(logger);
    
    if (recorder_instance->init(cfg) != SRSRAN_SUCCESS) {
      std::cerr << "Failed to initialize MBS recorder" << std::endl;
      return 1;
    }
    
    std::cout << "Starting recording..." << std::endl;
    std::cout << "Press Ctrl+C to stop early" << std::endl;
    std::cout << std::endl;
    
    // Start recording
    if (recorder_instance->start_recording() != SRSRAN_SUCCESS) {
      std::cerr << "Failed to start recording" << std::endl;
      return 1;
    }
    
    // Wait for recording to complete
    while (running && recorder_instance->is_recording()) {
      std::this_thread::sleep_for(std::chrono::seconds(1));
      
      // Print progress every 10 seconds
      static int progress_counter = 0;
      if (++progress_counter % 10 == 0) {
        uint64_t samples = recorder_instance->get_samples_recorded();
        double duration = recorder_instance->get_recording_duration();
        double progress = (duration / cfg.record_duration_s) * 100.0;
        
        std::cout << "Progress: " << std::fixed << std::setprecision(1) 
                  << progress << "% (" << duration << "s/" << cfg.record_duration_s << "s)" << std::endl;
      }
    }
    
    if (recorder_instance->is_recording()) {
      recorder_instance->stop_recording();
    }
    
    std::cout << std::endl;
    std::cout << "Recording completed successfully!" << std::endl;
    
    // Print final statistics
    auto metadata = recorder_instance->get_metadata();
    std::cout << "Final statistics:" << std::endl;
    std::cout << "  Samples recorded: " << metadata.sample_count << std::endl;
    std::cout << "  Duration: " << metadata.duration_s << " seconds" << std::endl;
    std::cout << "  File size: " << metadata.file_size_bytes / (1024.0 * 1024.0) << " MB" << std::endl;
    
    double avg_power, peak_power, snr_est;
    recorder_instance->get_signal_stats(avg_power, peak_power, snr_est);
    std::cout << "  Average power: " << avg_power << " dBm" << std::endl;
    std::cout << "  Peak power: " << peak_power << " dBm" << std::endl;
    std::cout << "  SNR estimate: " << snr_est << " dB" << std::endl;
    
  } catch (const std::exception& e) {
    std::cerr << "Exception: " << e.what() << std::endl;
    return 1;
  }
  
  std::cout << std::endl;
  std::cout << "Use recorded file with offline UE for testing:" << std::endl;
  std::cout << "  ./srsue_mbs --offline-file " << cfg.output_file << " ue_mbs.conf" << std::endl;
  
  return 0;
}
