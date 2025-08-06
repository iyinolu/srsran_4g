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
#include "srsran/common/standard_streams.h"
#include "srsran/common/string_helpers.h"

namespace srsue_mbs {

ue_mbs::ue_mbs() : 
  logger(srsran::logger_stdout("UE_MBS")),
  started(false),
  task_sched(512, 128)
{
  // Initialize pool
  pool.init();
}

ue_mbs::~ue_mbs()
{
  if (started) {
    stop();
  }
}

int ue_mbs::init(const ue_mbs_args_t& args_)
{
  args = args_;
  
  logger.set_level(srsran::str_to_log_level(args.log_level));
  logger.info("Initializing 5G MBS UE - Release 17");
  
  // Initialize radio
  if (init_radio() != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize radio");
    return SRSRAN_ERROR;
  }
  
  // Initialize PHY
  if (init_phy() != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize PHY");
    return SRSRAN_ERROR;
  }
  
  // Initialize stack
  if (init_stack() != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize stack");
    return SRSRAN_ERROR;
  }
  
  logger.info("5G MBS UE initialized successfully");
  logger.info("MBS Service ID: %d", args.mbs_service_id);
  logger.info("DL ARFCN: %d, Band: %d", args.dl_arfcn, args.band);
  
  return SRSRAN_SUCCESS;
}

void ue_mbs::stop()
{
  if (!started) {
    return;
  }
  
  logger.info("Stopping 5G MBS UE");
  
  // Stop components in reverse order
  if (rrc) {
    rrc->stop();
  }
  
  if (mac) {
    mac->stop();
  }
  
  if (phy) {
    phy->stop();
  }
  
  if (radio) {
    radio->stop();
  }
  
  started = false;
  logger.info("5G MBS UE stopped");
}

void ue_mbs::run_mbs()
{
  if (!started) {
    logger.error("UE not started, cannot run MBS");
    return;
  }
  
  logger.info("Starting MBS reception");
  
  // Start MBS session if configured
  if (args.mbs_service_id > 0) {
    if (start_mbs_session(args.mbs_service_id, args.mbs_session_id)) {
      logger.info("Started MBS session - Service ID: %d, Session ID: %d", 
                  args.mbs_service_id, args.mbs_session_id);
    } else {
      logger.error("Failed to start MBS session");
    }
  }
  
  // Main processing loop
  uint32_t tti = 0;
  while (started) {
    // Process PHY
    if (phy) {
      phy->run_tti(tti);
    }
    
    // Update metrics periodically
    if (tti % 1000 == 0) {  // Every 1000 TTIs (1 second at 1ms TTI)
      ue_mbs_metrics_t m;
      get_metrics(m);
      logger.debug("MBS metrics - Active sessions: %d, Throughput: %.1f kbps", 
                   m.nof_active_sessions, m.mbs_throughput_kbps);
    }
    
    tti++;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));  // 1ms TTI
  }
}

bool ue_mbs::start_mbs_session(uint32_t service_id, uint32_t session_id)
{
  if (!rrc) {
    logger.error("RRC not initialized");
    return false;
  }
  
  logger.info("Starting MBS session - Service ID: %d, Session ID: %d", service_id, session_id);
  
  // Configure PHY for MBS reception
  if (phy) {
    phy->set_mbs_config(args.mbs_service_id, session_id);
    phy->start_mbs_reception();
  }
  
  // Start RRC MBS reception
  bool success = rrc->start_mbs_reception(service_id);
  if (success) {
    logger.info("MBS session started successfully");
    
    // Setup MBS bearer
    setup_mbs_bearer();
  } else {
    logger.error("Failed to start MBS session");
  }
  
  return success;
}

void ue_mbs::stop_mbs_session()
{
  logger.info("Stopping MBS session");
  
  if (phy) {
    phy->stop_mbs_reception();
    phy->reset_mbs_config();
  }
  
  if (rrc) {
    rrc->stop_all_mbs_sessions();
  }
  
  logger.info("MBS session stopped");
}

void ue_mbs::handle_mbs_data(uint8_t* payload, uint32_t nof_bytes)
{
  logger.debug("Received MBS data: %d bytes", nof_bytes);
  
  // Forward to application layer or save to file
  // This is where the actual MBS content would be processed
  
  // Example: Write to multicast socket
  if (!args.mbs_ip_multicast.empty() && args.mbs_port > 0) {
    // Implementation would forward data to multicast address
    logger.debug("Forwarding MBS data to %s:%d", args.mbs_ip_multicast.c_str(), args.mbs_port);
  }
  
  // Update metrics
  metrics.nof_mbs_bytes_rx += nof_bytes;
  metrics.nof_mbs_pdus_rx++;
}

void ue_mbs::get_metrics(ue_mbs_metrics_t& m)
{
  m = metrics;
  
  // Get PHY metrics
  if (phy) {
    mbs_phy_metrics_t phy_m;
    phy->get_metrics(phy_m);
    m.mbs_bler = phy_m.mbs_bler;
    m.rsrp_dbm = phy_m.csi.rsrp_dbm;
    m.sinr_db = phy_m.csi.sinr_db;
  }
  
  // Get MAC metrics
  if (mac) {
    mbs_mac_metrics_t mac_m;
    mac->get_metrics(mac_m);
    m.mbs_throughput_kbps = mac_m.mbs_throughput_bps / 1000.0;
    m.nof_active_sessions = mac_m.nof_mbs_sessions_active;
  }
  
  // Get RRC metrics
  if (rrc) {
    std::vector<mbs_session_info_t> sessions;
    rrc->get_active_sessions(sessions);
    m.nof_active_sessions = sessions.size();
  }
}

// Private methods

int ue_mbs::init_radio()
{
  logger.info("Initializing radio");
  
  radio = std::make_unique<srsran::radio>();
  
  if (radio->init(args.rf, nullptr) != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize radio");
    return SRSRAN_ERROR;
  }
  
  // Set frequencies
  radio->set_rx_freq(0, args.rf.dl_freq);
  radio->set_tx_freq(0, args.rf.ul_freq);
  
  logger.info("Radio initialized - DL freq: %.1f MHz, UL freq: %.1f MHz", 
              args.rf.dl_freq / 1e6, args.rf.ul_freq / 1e6);
  
  return SRSRAN_SUCCESS;
}

int ue_mbs::init_phy()
{
  logger.info("Initializing PHY");
  
  phy = std::make_unique<phy_mbs>();
  
  if (phy->init(args.phy, radio.get()) != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize PHY");
    return SRSRAN_ERROR;
  }
  
  logger.info("PHY initialized");
  return SRSRAN_SUCCESS;
}

int ue_mbs::init_stack()
{
  logger.info("Initializing stack");
  
  // Initialize MAC
  mac = std::make_unique<mac_mbs>(&task_sched);
  if (mac->init(args.mac) != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize MAC");
    return SRSRAN_ERROR;
  }
  
  // Initialize RRC
  rrc = std::make_unique<rrc_mbs>(&task_sched);
  if (rrc->init(args.rrc) != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize RRC");
    return SRSRAN_ERROR;
  }
  
  started = true;
  logger.info("Stack initialized");
  return SRSRAN_SUCCESS;
}

void ue_mbs::setup_mbs_bearer()
{
  logger.info("Setting up MBS bearer");
  
  // Configure MAC logical channel for MBS
  mbs_lch_cfg_t lch_cfg = {};
  lch_cfg.lcid = 4;  // Example LCID for MBS
  lch_cfg.tmgi = args.mbs_service_id;
  lch_cfg.priority = 1;
  lch_cfg.bucket_size = 1000;
  lch_cfg.token_rate = 1000000;  // 1 Mbps
  lch_cfg.active = true;
  
  if (mac) {
    mac->setup_mbs_lcid(lch_cfg.lcid, lch_cfg);
  }
  
  logger.info("MBS bearer configured - LCID: %d, TMGI: %d", lch_cfg.lcid, lch_cfg.tmgi);
}

void ue_mbs::process_mbs_sib()
{
  logger.debug("Processing MBS SIB");
  
  // This would typically decode SIB13 for MBS system information
  // Implementation would depend on actual ASN.1 structures
}

} // namespace srsue_mbs
