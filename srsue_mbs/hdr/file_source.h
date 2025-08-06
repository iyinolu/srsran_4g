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

#ifndef SRSUE_MBS_FILE_SOURCE_H
#define SRSUE_MBS_FILE_SOURCE_H

#include "srsran/interfaces/radio_interfaces.h"
#include "srsran/common/logger.h"
#include "srsran/phy/utils/vector.h"
#include <fstream>
#include <memory>
#include <string>
#include <json/json.h>

namespace srsue_mbs {

/**
 * @brief File source configuration
 */
struct file_source_cfg_t {
  std::string          filename;           // Input file path
  std::string          metadata_file;      // Metadata file path (optional)
  double               sample_rate_hz;     // Sample rate in Hz
  bool                 repeat;             // Repeat file when end reached
  bool                 realtime;           // Real-time playback
  double               start_offset_s;     // Start offset in seconds
  double               duration_limit_s;   // Duration limit in seconds (0 = no limit)
  
  enum format_t {
    FORMAT_COMPLEX_FLOAT = 0,  // 32-bit complex float (fc32)
    FORMAT_COMPLEX_SHORT = 1,  // 16-bit complex short (sc16)
    FORMAT_AUTO          = 2   // Auto-detect from metadata
  } format;
};

/**
 * @brief File-based RF source for offline testing
 */
class file_source : public srsran::radio_interface_phy
{
public:
  file_source(srslog::basic_logger& logger);
  ~file_source();
  
  // Configuration
  int  init(const file_source_cfg_t& cfg);
  void stop();
  
  // radio_interface_phy implementation
  bool tx(srsran::rf_buffer_interface& buffer, const srsran::rf_timestamp_interface& tx_time) override;
  bool rx_now(srsran::rf_buffer_interface& buffer, srsran::rf_timestamp_interface& rxd_time) override;
  
  void set_tx_freq(uint32_t ch, double freq) override {}
  void set_rx_freq(uint32_t ch, double freq) override;
  
  void set_tx_gain(double gain) override {}
  void set_rx_gain(double gain) override {}
  void set_tx_gain_ch(uint32_t ch, double gain) override {}
  void set_rx_gain_ch(uint32_t ch, double gain) override {}
  
  double get_tx_gain() override { return 0.0; }
  double get_rx_gain() override { return 0.0; }
  
  void set_tx_srate(double srate) override {}
  void set_rx_srate(double srate) override;
  
  void set_channel_rx_offset(uint32_t ch, int32_t offset_samples) override {}
  
  double get_tx_srate() override { return cfg_.sample_rate_hz; }
  double get_rx_srate() override { return cfg_.sample_rate_hz; }
  
  srsran::rf_info_t* get_info() override;
  
  bool get_metrics(srsran::rf_metrics_t* metrics) override;
  
  void start_rx_stream(bool now) override;
  void stop_rx_stream() override;
  void flush_buffer() override {}
  
  bool has_rssi() override { return false; }
  float get_rssi() override { return 0.0; }
  
  void start_agc(bool tx_gain_same_rx = false) override {}
  void set_agc_enable(bool enable) override {}
  
  bool is_continuous_tx() override { return false; }
  bool get_is_start_of_burst() override { return false; }
  bool is_init() override { return initialized; }
  void reset() override {}
  
  srsran_rf_info_t* get_rf_info() override;
  
  // Additional methods for file source
  bool     is_eof() const { return eof_reached; }
  uint64_t get_samples_read() const { return samples_read; }
  double   get_playback_time() const;
  void     seek(double time_s);
  bool     load_metadata();

private:
  // File I/O
  int  open_file();
  void close_file();
  int  read_samples(cf_t* buffer, uint32_t nof_samples);
  
  // Format conversion
  void convert_sc16_to_cf(const int16_t* input, cf_t* output, uint32_t nof_samples);
  
  // Timing
  void update_timestamp();
  void wait_for_realtime();

private:
  // Logger
  srslog::basic_logger&        logger;
  
  // Configuration
  file_source_cfg_t            cfg_;
  bool                         initialized;
  
  // File handling
  std::ifstream                input_file;
  bool                         file_opened;
  bool                         eof_reached;
  uint64_t                     file_size_bytes;
  uint64_t                     file_position;
  
  // Metadata
  Json::Value                  metadata;
  bool                         metadata_loaded;
  
  // Sample tracking
  uint64_t                     samples_read;
  uint64_t                     total_samples;
  double                       current_time_s;
  
  // Timing for real-time playback
  std::chrono::steady_clock::time_point start_time;
  std::chrono::steady_clock::time_point last_read_time;
  
  // RF info
  srsran_rf_info_t             rf_info;
  
  // Buffers
  std::vector<int16_t>         temp_buffer_sc16;
  
  // State
  bool                         streaming;
  double                       center_freq_hz;
};

} // namespace srsue_mbs

#endif // SRSUE_MBS_FILE_SOURCE_H
