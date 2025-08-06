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

#ifndef SRSUE_MBS_RECORDER_H
#define SRSUE_MBS_RECORDER_H

#include "srsran/interfaces/radio_interfaces.h"
#include "srsran/common/logger.h"
#include "srsran/phy/rf/rf.h"
#include "srsran/phy/utils/vector.h"
#include <fstream>
#include <memory>
#include <thread>
#include <atomic>

namespace srsue_mbs {

/**
 * @brief MBS Recording Configuration
 */
struct mbs_recorder_cfg_t {
  // RF Configuration
  double               center_freq_hz;     // Center frequency in Hz
  double               sample_rate_hz;     // Sample rate in Hz
  double               rx_gain_db;         // RX gain in dB
  std::string          device_args;        // Device arguments
  uint32_t             nof_antennas;       // Number of antennas
  
  // Recording Configuration  
  std::string          output_file;        // Output file path (.dat for IQ, .mat for MATLAB)
  std::string          metadata_file;      // Metadata file path (.json)
  uint32_t             record_duration_s;  // Recording duration in seconds
  bool                 enable_agc;         // Enable automatic gain control
  
  // MBS Specific
  uint32_t             band;               // NR band
  uint32_t             arfcn;              // ARFCN
  uint32_t             mbs_service_id;     // Target MBS Service ID
  std::string          mbs_session_info;   // Additional MBS session info
  
  // File Format
  enum format_t {
    FORMAT_COMPLEX_FLOAT = 0,  // 32-bit complex float (fc32)
    FORMAT_COMPLEX_SHORT = 1,  // 16-bit complex short (sc16)
    FORMAT_MATLAB        = 2   // MATLAB format
  } format;
};

/**
 * @brief Recording Metadata
 */
struct recording_metadata_t {
  // Timing information
  std::string          timestamp;          // Recording start timestamp
  uint64_t             sample_count;       // Total samples recorded
  double               duration_s;         // Recording duration
  
  // RF parameters
  double               center_freq_hz;     // Center frequency
  double               sample_rate_hz;     // Sample rate
  double               rx_gain_db;         // RX gain used
  
  // Signal characteristics
  double               avg_power_dbm;      // Average received power
  double               peak_power_dbm;     // Peak received power
  double               snr_estimate_db;    // SNR estimate
  
  // MBS information
  uint32_t             band;               // NR band
  uint32_t             arfcn;              // ARFCN
  uint32_t             mbs_service_id;     // MBS Service ID
  std::vector<uint32_t> detected_pcis;     // Detected PCIs
  
  // File information
  std::string          filename;           // Recording filename
  uint64_t             file_size_bytes;    // File size
  std::string          format;             // File format
};

/**
 * @brief MBS RF Recorder Class
 */
class mbs_recorder 
{
public:
  mbs_recorder(srslog::basic_logger& logger);
  ~mbs_recorder();
  
  // Configuration
  int  init(const mbs_recorder_cfg_t& cfg);
  void stop();
  
  // Recording control
  int  start_recording();
  void stop_recording();
  bool is_recording() const { return recording_active.load(); }
  
  // Status and metrics
  recording_metadata_t get_metadata() const;
  uint64_t get_samples_recorded() const { return samples_recorded.load(); }
  double   get_recording_duration() const;
  
  // Signal analysis
  void enable_signal_analysis(bool enable) { analyze_signal = enable; }
  void get_signal_stats(double& avg_power, double& peak_power, double& snr_est) const;

private:
  // Recording thread
  void recording_thread();
  void process_samples(cf_t* samples, uint32_t nof_samples);
  
  // Signal analysis
  void analyze_samples(cf_t* samples, uint32_t nof_samples);
  void update_power_stats(cf_t* samples, uint32_t nof_samples);
  
  // File I/O
  int  open_output_file();
  void close_output_file();
  void write_samples_to_file(cf_t* samples, uint32_t nof_samples);
  void write_metadata_file();
  
  // Utilities
  std::string get_timestamp_string() const;
  void log_recording_status();

private:
  // Logger
  srslog::basic_logger&        logger;
  
  // Configuration
  mbs_recorder_cfg_t           cfg;
  bool                         initialized;
  
  // RF Interface
  srsran_rf_t                  rf_device;
  bool                         rf_initialized;
  
  // Recording control
  std::atomic<bool>            recording_active;
  std::atomic<bool>            stop_requested;
  std::unique_ptr<std::thread> recording_thread_ptr;
  
  // Buffers
  cf_t*                        rx_buffer;
  uint32_t                     buffer_size;
  
  // File handling
  std::ofstream                output_file;
  bool                         file_opened;
  
  // Statistics
  std::atomic<uint64_t>        samples_recorded;
  std::chrono::steady_clock::time_point start_time;
  std::chrono::steady_clock::time_point end_time;
  
  // Signal analysis
  bool                         analyze_signal;
  double                       power_sum;
  double                       power_peak;
  uint64_t                     power_samples;
  double                       noise_floor_estimate;
  
  // Metadata
  mutable std::mutex           metadata_mutex;
  recording_metadata_t         metadata;
};

} // namespace srsue_mbs

#endif // SRSUE_MBS_RECORDER_H
