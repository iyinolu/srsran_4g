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
#include "srsran/phy/utils/vector.h"
#include "srsran/common/standard_streams.h"
#include <iomanip>
#include <sstream>
#include <json/json.h>

namespace srsue_mbs {

mbs_recorder::mbs_recorder(srslog::basic_logger& logger) :
  logger(logger),
  initialized(false),
  rf_initialized(false),
  recording_active(false),
  stop_requested(false),
  recording_thread_ptr(nullptr),
  rx_buffer(nullptr),
  buffer_size(0),
  file_opened(false),
  samples_recorded(0),
  analyze_signal(true),
  power_sum(0.0),
  power_peak(0.0),
  power_samples(0),
  noise_floor_estimate(-100.0)
{
  memset(&rf_device, 0, sizeof(rf_device));
  memset(&metadata, 0, sizeof(metadata));
}

mbs_recorder::~mbs_recorder()
{
  stop();
}

int mbs_recorder::init(const mbs_recorder_cfg_t& cfg)
{
  cfg_ = cfg;
  
  logger.info("Initializing MBS Recorder");
  logger.info("  Center frequency: %.3f MHz", cfg.center_freq_hz / 1e6);
  logger.info("  Sample rate: %.3f MHz", cfg.sample_rate_hz / 1e6);
  logger.info("  RX gain: %.1f dB", cfg.rx_gain_db);
  logger.info("  Output file: %s", cfg.output_file.c_str());
  
  // Initialize RF device
  srsran_rf_args_t rf_args = {};
  rf_args.device_name = (char*)"auto";
  rf_args.device_args = (char*)cfg.device_args.c_str();
  rf_args.nof_antennas = cfg.nof_antennas;
  
  if (srsran_rf_open_devname(&rf_device, rf_args.device_name, rf_args.device_args, rf_args.nof_antennas) != SRSRAN_SUCCESS) {
    logger.error("Failed to open RF device");
    return SRSRAN_ERROR;
  }
  
  rf_initialized = true;
  logger.info("RF device opened successfully");
  
  // Configure RF parameters
  srsran_rf_set_rx_srate(&rf_device, cfg.sample_rate_hz);
  srsran_rf_set_rx_freq(&rf_device, 0, cfg.center_freq_hz);
  srsran_rf_set_rx_gain(&rf_device, cfg.rx_gain_db);
  
  if (cfg.enable_agc) {
    srsran_rf_set_rx_gain_ch(&rf_device, 0, cfg.rx_gain_db);
    logger.info("AGC enabled");
  }
  
  // Allocate RX buffer (1 second worth of samples)
  buffer_size = (uint32_t)cfg.sample_rate_hz;
  rx_buffer = srsran_vec_cf_malloc(buffer_size);
  if (!rx_buffer) {
    logger.error("Failed to allocate RX buffer");
    return SRSRAN_ERROR;
  }
  
  // Initialize metadata
  metadata.center_freq_hz = cfg.center_freq_hz;
  metadata.sample_rate_hz = cfg.sample_rate_hz;
  metadata.rx_gain_db = cfg.rx_gain_db;
  metadata.band = cfg.band;
  metadata.arfcn = cfg.arfcn;
  metadata.mbs_service_id = cfg.mbs_service_id;
  metadata.filename = cfg.output_file;
  
  switch (cfg.format) {
    case mbs_recorder_cfg_t::FORMAT_COMPLEX_FLOAT:
      metadata.format = "complex_float32";
      break;
    case mbs_recorder_cfg_t::FORMAT_COMPLEX_SHORT:
      metadata.format = "complex_int16";
      break;
    case mbs_recorder_cfg_t::FORMAT_MATLAB:
      metadata.format = "matlab";
      break;
  }
  
  initialized = true;
  logger.info("MBS Recorder initialized successfully");
  
  return SRSRAN_SUCCESS;
}

void mbs_recorder::stop()
{
  if (recording_active.load()) {
    stop_recording();
  }
  
  if (rf_initialized) {
    srsran_rf_close(&rf_device);
    rf_initialized = false;
  }
  
  if (rx_buffer) {
    srsran_vec_free(rx_buffer);
    rx_buffer = nullptr;
  }
  
  initialized = false;
  logger.info("MBS Recorder stopped");
}

int mbs_recorder::start_recording()
{
  if (!initialized) {
    logger.error("Recorder not initialized");
    return SRSRAN_ERROR;
  }
  
  if (recording_active.load()) {
    logger.warning("Recording already active");
    return SRSRAN_SUCCESS;
  }
  
  logger.info("Starting MBS recording");
  logger.info("  Duration: %d seconds", cfg_.record_duration_s);
  logger.info("  Expected file size: %.1f MB", 
              (cfg_.sample_rate_hz * cfg_.record_duration_s * 8) / (1024.0 * 1024.0));
  
  // Open output file
  if (open_output_file() != SRSRAN_SUCCESS) {
    return SRSRAN_ERROR;
  }
  
  // Reset statistics
  samples_recorded.store(0);
  power_sum = 0.0;
  power_peak = 0.0;
  power_samples = 0;
  
  // Start RF streaming
  srsran_rf_start_rx_stream(&rf_device, false);
  
  // Record start time
  start_time = std::chrono::steady_clock::now();
  metadata.timestamp = get_timestamp_string();
  
  // Start recording thread
  recording_active.store(true);
  stop_requested.store(false);
  recording_thread_ptr = std::make_unique<std::thread>(&mbs_recorder::recording_thread, this);
  
  logger.info("MBS recording started");
  return SRSRAN_SUCCESS;
}

void mbs_recorder::stop_recording()
{
  if (!recording_active.load()) {
    return;
  }
  
  logger.info("Stopping MBS recording");
  
  stop_requested.store(true);
  
  if (recording_thread_ptr && recording_thread_ptr->joinable()) {
    recording_thread_ptr->join();
    recording_thread_ptr.reset();
  }
  
  // Stop RF streaming
  if (rf_initialized) {
    srsran_rf_stop_rx_stream(&rf_device);
  }
  
  // Record end time
  end_time = std::chrono::steady_clock::now();
  
  // Close output file
  close_output_file();
  
  // Write metadata
  write_metadata_file();
  
  recording_active.store(false);
  
  // Log final statistics
  uint64_t total_samples = samples_recorded.load();
  double duration = get_recording_duration();
  double file_size_mb = (total_samples * 8) / (1024.0 * 1024.0);
  
  logger.info("MBS recording completed");
  logger.info("  Samples recorded: %lu", total_samples);
  logger.info("  Duration: %.2f seconds", duration);
  logger.info("  File size: %.1f MB", file_size_mb);
  logger.info("  Average power: %.1f dBm", 10 * log10(power_sum / power_samples) + 30);
}

void mbs_recorder::recording_thread()
{
  logger.info("Recording thread started");
  
  uint32_t samples_per_read = buffer_size / 10; // 100ms chunks
  cf_t* temp_buffer = srsran_vec_cf_malloc(samples_per_read);
  
  if (!temp_buffer) {
    logger.error("Failed to allocate temporary buffer");
    return;
  }
  
  uint32_t status_counter = 0;
  auto duration_limit = std::chrono::seconds(cfg_.record_duration_s);
  
  while (!stop_requested.load()) {
    // Check if recording duration exceeded
    auto elapsed = std::chrono::steady_clock::now() - start_time;
    if (elapsed >= duration_limit) {
      logger.info("Recording duration limit reached");
      break;
    }
    
    // Receive samples
    int nof_samples = srsran_rf_recv_with_time(&rf_device, temp_buffer, samples_per_read, true, nullptr, nullptr);
    
    if (nof_samples > 0) {
      process_samples(temp_buffer, nof_samples);
      
      // Status update every 1000 reads (approximately every 100 seconds at 100ms reads)
      if (++status_counter % 1000 == 0) {
        log_recording_status();
      }
    } else if (nof_samples < 0) {
      logger.error("RF receive error");
      break;
    }
  }
  
  srsran_vec_free(temp_buffer);
  logger.info("Recording thread finished");
}

void mbs_recorder::process_samples(cf_t* samples, uint32_t nof_samples)
{
  // Analyze signal if enabled
  if (analyze_signal) {
    analyze_samples(samples, nof_samples);
  }
  
  // Write samples to file
  write_samples_to_file(samples, nof_samples);
  
  // Update sample counter
  samples_recorded.fetch_add(nof_samples);
}

void mbs_recorder::analyze_samples(cf_t* samples, uint32_t nof_samples)
{
  update_power_stats(samples, nof_samples);
}

void mbs_recorder::update_power_stats(cf_t* samples, uint32_t nof_samples)
{
  for (uint32_t i = 0; i < nof_samples; i++) {
    float power = std::norm(samples[i]);
    power_sum += power;
    
    if (power > power_peak) {
      power_peak = power;
    }
  }
  
  power_samples += nof_samples;
}

int mbs_recorder::open_output_file()
{
  std::ios_base::openmode mode = std::ios::binary;
  
  output_file.open(cfg_.output_file, mode);
  if (!output_file.is_open()) {
    logger.error("Failed to open output file: %s", cfg_.output_file.c_str());
    return SRSRAN_ERROR;
  }
  
  file_opened = true;
  logger.info("Output file opened: %s", cfg_.output_file.c_str());
  
  return SRSRAN_SUCCESS;
}

void mbs_recorder::close_output_file()
{
  if (file_opened) {
    output_file.close();
    file_opened = false;
    
    // Get file size
    std::ifstream file(cfg_.output_file, std::ios::binary | std::ios::ate);
    if (file.is_open()) {
      metadata.file_size_bytes = file.tellg();
      file.close();
    }
  }
}

void mbs_recorder::write_samples_to_file(cf_t* samples, uint32_t nof_samples)
{
  if (!file_opened) {
    return;
  }
  
  switch (cfg_.format) {
    case mbs_recorder_cfg_t::FORMAT_COMPLEX_FLOAT:
      // Write as 32-bit complex float (native format)
      output_file.write(reinterpret_cast<const char*>(samples), nof_samples * sizeof(cf_t));
      break;
      
    case mbs_recorder_cfg_t::FORMAT_COMPLEX_SHORT:
      // Convert to 16-bit complex short
      for (uint32_t i = 0; i < nof_samples; i++) {
        int16_t real_part = (int16_t)(std::real(samples[i]) * 32767.0f);
        int16_t imag_part = (int16_t)(std::imag(samples[i]) * 32767.0f);
        output_file.write(reinterpret_cast<const char*>(&real_part), sizeof(int16_t));
        output_file.write(reinterpret_cast<const char*>(&imag_part), sizeof(int16_t));
      }
      break;
      
    case mbs_recorder_cfg_t::FORMAT_MATLAB:
      // For MATLAB format, we'll still write as complex float but add .mat extension handling
      output_file.write(reinterpret_cast<const char*>(samples), nof_samples * sizeof(cf_t));
      break;
  }
}

void mbs_recorder::write_metadata_file()
{
  if (cfg_.metadata_file.empty()) {
    return;
  }
  
  // Update metadata with final values
  metadata.sample_count = samples_recorded.load();
  metadata.duration_s = get_recording_duration();
  
  if (power_samples > 0) {
    metadata.avg_power_dbm = 10 * log10(power_sum / power_samples) + 30;
    metadata.peak_power_dbm = 10 * log10(power_peak) + 30;
    metadata.snr_estimate_db = metadata.avg_power_dbm - noise_floor_estimate;
  }
  
  // Create JSON metadata
  Json::Value root;
  root["recording_info"]["timestamp"] = metadata.timestamp;
  root["recording_info"]["duration_seconds"] = metadata.duration_s;
  root["recording_info"]["sample_count"] = (Json::UInt64)metadata.sample_count;
  
  root["rf_config"]["center_frequency_hz"] = metadata.center_freq_hz;
  root["rf_config"]["sample_rate_hz"] = metadata.sample_rate_hz;
  root["rf_config"]["rx_gain_db"] = metadata.rx_gain_db;
  root["rf_config"]["band"] = metadata.band;
  root["rf_config"]["arfcn"] = metadata.arfcn;
  
  root["signal_analysis"]["avg_power_dbm"] = metadata.avg_power_dbm;
  root["signal_analysis"]["peak_power_dbm"] = metadata.peak_power_dbm;
  root["signal_analysis"]["snr_estimate_db"] = metadata.snr_estimate_db;
  
  root["mbs_info"]["service_id"] = metadata.mbs_service_id;
  
  root["file_info"]["filename"] = metadata.filename;
  root["file_info"]["format"] = metadata.format;
  root["file_info"]["size_bytes"] = (Json::UInt64)metadata.file_size_bytes;
  
  // Write metadata file
  std::ofstream metadata_file(cfg_.metadata_file);
  if (metadata_file.is_open()) {
    Json::StreamWriterBuilder builder;
    builder["indentation"] = "  ";
    std::unique_ptr<Json::StreamWriter> writer(builder.newStreamWriter());
    writer->write(root, &metadata_file);
    metadata_file.close();
    
    logger.info("Metadata written to: %s", cfg_.metadata_file.c_str());
  } else {
    logger.error("Failed to write metadata file: %s", cfg_.metadata_file.c_str());
  }
}

std::string mbs_recorder::get_timestamp_string() const
{
  auto now = std::chrono::system_clock::now();
  auto time_t = std::chrono::system_clock::to_time_t(now);
  
  std::stringstream ss;
  ss << std::put_time(std::localtime(&time_t), "%Y-%m-%d_%H-%M-%S");
  return ss.str();
}

void mbs_recorder::log_recording_status()
{
  uint64_t samples = samples_recorded.load();
  double duration = get_recording_duration();
  double data_rate_mbps = (samples * 8) / (duration * 1e6);
  
  logger.info("Recording status: %lu samples, %.1f seconds, %.1f Mbps", 
              samples, duration, data_rate_mbps);
}

double mbs_recorder::get_recording_duration() const
{
  if (recording_active.load()) {
    auto now = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(now - start_time);
    return duration.count() / 1000.0;
  } else {
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
    return duration.count() / 1000.0;
  }
}

recording_metadata_t mbs_recorder::get_metadata() const
{
  std::lock_guard<std::mutex> lock(metadata_mutex);
  return metadata;
}

void mbs_recorder::get_signal_stats(double& avg_power, double& peak_power, double& snr_est) const
{
  if (power_samples > 0) {
    avg_power = 10 * log10(power_sum / power_samples) + 30;
    peak_power = 10 * log10(power_peak) + 30;
    snr_est = avg_power - noise_floor_estimate;
  } else {
    avg_power = peak_power = snr_est = 0.0;
  }
}

} // namespace srsue_mbs
