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

#include "../../hdr/phy/phy_mbs.h"
#include "srsran/common/standard_streams.h"
#include "srsran/phy/common/phy_common_nr.h"

namespace srsue_mbs {

phy_mbs::phy_mbs(srslog::basic_logger& logger) :
  logger(logger),
  radio_ptr(nullptr),
  mac_ptr(nullptr),
  rrc_ptr(nullptr),
  task_sched_ptr(nullptr),
  initialized(false),
  cell_search_in_progress(false),
  serving_cell_configured(false),
  mbs_configured(false),
  tti_count(0),
  buffer_pool(nullptr),
  dci_received(false)
{
  // Initialize cell information
  memset(&serving_cell, 0, sizeof(serving_cell));
  
  // Initialize MBS configuration
  memset(&mbs_cfg, 0, sizeof(mbs_cfg));
  
  // Initialize metrics
  reset_metrics();
  
  // Initialize processing buffer
  sf_buffer = nullptr;
}

phy_mbs::~phy_mbs()
{
  stop();
}

int phy_mbs::init(const phy_mbs_cfg_t& cfg,
                  srsran::radio_interface_phy* radio,
                  mac_interface_phy_nr* mac,
                  rrc_interface_phy* rrc,
                  srsran::task_sched_handle* task_sched)
{
  cfg_ = cfg;
  radio_ptr = radio;
  mac_ptr = mac;
  rrc_ptr = rrc;
  task_sched_ptr = task_sched;
  
  // Initialize buffer pool
  buffer_pool = srsran::byte_buffer_pool::get_instance();
  
  // Initialize NR PHY components
  if (init_nr_phy() != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize NR PHY");
    return SRSRAN_ERROR;
  }
  
  // Configure radio
  if (radio_ptr) {
    srsran::rf_timestamp_t ts = {};
    radio_ptr->set_rx_freq(0, cfg.dl_center_freq);
    radio_ptr->set_rx_gain(0, cfg.rx_gain);
    radio_ptr->start_rx_stream(false, &ts);
  }
  
  initialized = true;
  logger.info("PHY MBS initialized");
  
  return SRSRAN_SUCCESS;
}

void phy_mbs::stop()
{
  if (radio_ptr) {
    radio_ptr->stop_rx_stream();
  }
  
  // Free NR PHY components
  if (initialized) {
    srsran_ue_cellsearch_nr_free(&cell_search);
    srsran_ue_dl_nr_free(&ue_dl);
    srsran_ue_pdcch_nr_free(&ue_pdcch);
    srsran_ue_pdsch_nr_free(&ue_pdsch);
  }
  
  // Free processing buffers
  if (sf_buffer) {
    srsran_vec_free(sf_buffer);
    sf_buffer = nullptr;
  }
  
  initialized = false;
  serving_cell_configured = false;
  mbs_configured = false;
  
  logger.info("PHY MBS stopped");
}

void phy_mbs::run_tti()
{
  if (!initialized) {
    return;
  }
  
  tti_count++;
  
  // Receive and process subframe
  process_subframe();
  
  // Update metrics
  update_metrics();
}

int phy_mbs::set_config(const phy_interface_rrc::phy_cfg_t& cfg)
{
  logger.info("Setting PHY configuration: ARFCN=%d", cfg.dl_arfcn);
  
  // Convert ARFCN to frequency
  double dl_freq = srsran_nr_arfcn_to_freq(cfg.dl_arfcn);
  
  if (radio_ptr) {
    radio_ptr->set_rx_freq(0, dl_freq);
  }
  
  cfg_.dl_arfcn = cfg.dl_arfcn;
  cfg_.dl_center_freq = dl_freq;
  
  return SRSRAN_SUCCESS;
}

int phy_mbs::set_cell_config(const phy_interface_rrc::cell_cfg_t& cfg)
{
  logger.info("Setting cell configuration: PCI=%d, ARFCN=%d", cfg.pci, cfg.dl_arfcn);
  
  serving_cell.pci = cfg.pci;
  serving_cell.arfcn = cfg.dl_arfcn;
  serving_cell_configured = true;
  
  // Configure NR cell parameters
  configure_nr_cell();
  
  return SRSRAN_SUCCESS;
}

int phy_mbs::set_mbs_config(const phy_interface_mac_nr::mbs_cfg_t& cfg)
{
  logger.info("Setting MBS configuration: session_id=%d, G-RNTI=0x%04x, enable=%s",
              cfg.session_id, cfg.g_rnti, cfg.enable ? "true" : "false");
  
  mbs_cfg.session_id = cfg.session_id;
  mbs_cfg.g_rnti = cfg.g_rnti;
  mbs_cfg.enable = cfg.enable;
  mbs_configured = cfg.enable;
  
  if (cfg.enable) {
    // Configure PDCCH monitoring for G-RNTI
    configure_mbs_pdcch_monitoring();
  }
  
  return SRSRAN_SUCCESS;
}

void phy_mbs::cell_search_start()
{
  logger.info("Starting cell search");
  cell_search_in_progress = true;
  
  // Configure cell search parameters
  cell_search_cfg.band = cfg_.band;
  cell_search_cfg.arfcn = cfg_.dl_arfcn;
  
  // Start cell search procedure
  start_cell_search_procedure();
}

void phy_mbs::read_system_information()
{
  logger.info("Reading system information");
  
  // Start reading MIB and SIBs
  if (serving_cell_configured) {
    start_sib_acquisition();
  }
}

void phy_mbs::request_system_information(uint32_t sib_index)
{
  logger.info("Requesting SIB%d", sib_index);
  
  if (sib_index == 13) {
    // Request SIB13 for MBS configuration
    start_sib13_acquisition();
  }
}

int phy_mbs::init_nr_phy()
{
  // Initialize NR PHY components (cell search, PDCCH, PDSCH, etc.)
  logger.info("Initializing NR PHY components");
  
  // Initialize NR cell search
  if (srsran_ue_cellsearch_nr_init(&cell_search, &cfg_.cell_search_cfg) != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize NR cell search");
    return SRSRAN_ERROR;
  }
  
  // Initialize NR UE receiver
  if (srsran_ue_dl_nr_init(&ue_dl, &cfg_.ue_dl_cfg) != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize NR UE DL");
    return SRSRAN_ERROR;
  }
  
  // Initialize PDCCH decoder
  if (srsran_ue_pdcch_nr_init(&ue_pdcch, &cfg_.pdcch_cfg) != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize NR PDCCH");
    return SRSRAN_ERROR;
  }
  
  // Initialize PDSCH decoder  
  if (srsran_ue_pdsch_nr_init(&ue_pdsch, &cfg_.pdsch_cfg) != SRSRAN_SUCCESS) {
    logger.error("Failed to initialize NR PDSCH");
    return SRSRAN_ERROR;
  }
  
  // Allocate processing buffers
  sf_buffer = srsran_vec_cf_malloc(cfg_.srate_hz / 1000); // 1ms buffer
  if (!sf_buffer) {
    logger.error("Failed to allocate subframe buffer");
    return SRSRAN_ERROR;
  }
  
  logger.info("NR PHY components initialized successfully");
  return SRSRAN_SUCCESS;
}

void phy_mbs::configure_nr_cell()
{
  if (!serving_cell_configured) {
    return;
  }
  
  logger.info("Configuring NR cell: PCI=%d", serving_cell.pci);
  
  // Configure NR cell parameters for MBS reception
  // This includes configuring the synchronization, PDCCH monitoring, etc.
}

void phy_mbs::configure_mbs_pdcch_monitoring()
{
  if (!mbs_configured) {
    return;
  }
  
  logger.info("Configuring PDCCH monitoring for G-RNTI 0x%04x", mbs_cfg.g_rnti);
  
  // Configure PDCCH search spaces and monitoring for MBS
  // This includes setting up the G-RNTI for DCI format monitoring
}

void phy_mbs::start_cell_search_procedure()
{
  logger.info("Executing cell search procedure");
  
  if (!radio_ptr || !initialized) {
    logger.error("Radio not initialized for cell search");
    return;
  }
  
  // Perform actual NR cell search
  srsran_ue_cellsearch_nr_result_t search_result = {};
  
  // Get samples for cell search
  cf_t* search_buffer = srsran_vec_cf_malloc(cfg_.srate_hz / 10); // 100ms buffer
  if (!search_buffer) {
    logger.error("Failed to allocate cell search buffer");
    return;
  }
  
  // Receive samples for cell search
  srsran::rf_timestamp_t ts = {};
  int nof_samples = radio_ptr->recv_with_time(search_buffer, cfg_.srate_hz / 10, true, &ts);
  
  if (nof_samples > 0) {
    // Execute NR cell search
    int ret = srsran_ue_cellsearch_nr_scan(&cell_search, search_buffer, nof_samples, &search_result);
    
    if (ret == SRSRAN_SUCCESS && search_result.found) {
      logger.info("NR Cell found: PCI=%d, RSRP=%.1f dBm, CFO=%.1f Hz", 
                  search_result.pci, search_result.rsrp_dbm, search_result.cfo_hz);
      
      // Report cell search result to RRC
      phy_interface_rrc_nr::cell_search_result_t result = {};
      result.found = true;
      result.pci = search_result.pci;
      result.arfcn = cfg_.dl_arfcn;
      result.rsrp_dbm = search_result.rsrp_dbm;
      
      cell_search_in_progress = false;
      
      if (rrc_ptr) {
        rrc_ptr->cell_search_completed(result);
      }
    } else {
      logger.warning("NR cell search failed, retrying...");
      
      // Retry cell search after delay
      if (task_sched_ptr) {
        task_sched_ptr->defer_task(5000, [this]() { start_cell_search_procedure(); });
      }
    }
  } else {
    logger.error("Failed to receive samples for cell search");
  }
  
  srsran_vec_free(search_buffer);
}

void phy_mbs::start_sib_acquisition()
{
  logger.info("Starting SIB acquisition");
  
  // Simulate SIB1 acquisition
  if (task_sched_ptr) {
    task_sched_ptr->defer_task(500, [this]() {
      // Simulate receiving SIB1
      simulate_sib1_reception();
    });
  }
}

void phy_mbs::start_sib13_acquisition()
{
  logger.info("Starting SIB13 acquisition");
  
  // Simulate SIB13 acquisition for MBS configuration
  if (task_sched_ptr) {
    task_sched_ptr->defer_task(1000, [this]() {
      // Simulate receiving SIB13
      simulate_sib13_reception();
    });
  }
}

void phy_mbs::simulate_sib1_reception()
{
  logger.info("Simulating SIB1 reception");
  
  // Create a simple SIB1 message indicating SIB13 is available
  if (rrc_ptr) {
    // In real implementation, this would be actual SIB1 content
    asn1::rrc_nr::sib1_s sib1;
    sib1.si_sched_info_present = true;
    
    rrc_ptr->handle_sib1(sib1);
  }
}

void phy_mbs::simulate_sib13_reception()
{
  logger.info("Simulating SIB13 reception");
  
  // Create a simple SIB13 message with MBS session information
  if (rrc_ptr) {
    // In real implementation, this would be actual SIB13 content
    uint8_t sib13_data[] = {0x01, 0x02, 0x03, 0x04}; // Simulated SIB13
    rrc_ptr->handle_sib13(sib13_data, sizeof(sib13_data));
  }
}

void phy_mbs::process_subframe()
{
  if (!serving_cell_configured) {
    return;
  }
  
  // Get samples from radio
  cf_t* buffer = nullptr;
  uint32_t nof_samples = cfg_.srate_hz / 1000; // 1ms worth of samples
  
  if (radio_ptr) {
    srsran::rf_timestamp_t ts = {};
    buffer = radio_ptr->get_rx_buffer(0);
    
    if (buffer) {
      // Process NR subframe
      process_nr_subframe(buffer, nof_samples);
    }
  }
}

void phy_mbs::process_nr_subframe(cf_t* buffer, uint32_t nof_samples)
{
  // Process NR subframe for MBS content
  if (!mbs_configured) {
    return;
  }
  
  // Decode PDCCH for MBS DCI
  if (decode_mbs_pdcch(buffer, nof_samples)) {
    // Decode PDSCH for MBS data
    decode_mbs_pdsch(buffer, nof_samples);
  }
}

bool phy_mbs::decode_mbs_pdcch(cf_t* buffer, uint32_t nof_samples)
{
  if (!mbs_configured || !serving_cell_configured) {
    return false;
  }
  
  // Perform actual PDCCH blind decoding for G-RNTI
  srsran_dci_dl_nr_t dci_dl = {};
  srsran_dci_location_t dci_location = {};
  
  // Configure search space for G-RNTI
  srsran_search_space_t search_space = {};
  search_space.type = srsran_search_space_type_common_0; // Common search space
  search_space.nof_candidates[0] = 4; // Aggregation level 1
  search_space.nof_candidates[1] = 2; // Aggregation level 2
  search_space.nof_candidates[2] = 1; // Aggregation level 4
  search_space.nof_candidates[3] = 1; // Aggregation level 8
  
  // Set up DCI configuration for G-RNTI
  srsran_dci_cfg_nr_t dci_cfg = {};
  dci_cfg.bwp_dl_initial_bw = serving_cell.dl_bw;
  dci_cfg.bwp_ul_initial_bw = serving_cell.ul_bw;
  dci_cfg.monitor_common = true;
  dci_cfg.monitor_0_0_and_1_0 = true;
  
  // Search for DCI with G-RNTI
  for (uint32_t L = 0; L < SRSRAN_SEARCH_SPACE_NOF_AGGREGATION_LEVELS_NR; L++) {
    uint32_t nof_candidates = search_space.nof_candidates[L];
    
    for (uint32_t candidate = 0; candidate < nof_candidates; candidate++) {
      dci_location.L = 1U << L; // Aggregation level
      dci_location.ncce = candidate * dci_location.L;
      
      // Try to decode DCI format 1_0 for G-RNTI
      if (srsran_ue_pdcch_nr_decode_dci(&ue_pdcch, &dci_cfg, tti_count % 10240, 
                                        mbs_cfg.g_rnti, &dci_location, &dci_dl) == SRSRAN_SUCCESS) {
        
        logger.debug("Decoded MBS DCI format 1_0 for G-RNTI 0x%04x", mbs_cfg.g_rnti);
        
        // Store DCI information for PDSCH decoding
        last_dci_dl = dci_dl;
        dci_received = true;
        
        return true;
      }
    }
  }
  
  return false;
}

bool phy_mbs::decode_mbs_pdsch(cf_t* buffer, uint32_t nof_samples)
{
  if (!dci_received || !mbs_configured) {
    return false;
  }
  
  logger.debug("Decoding MBS PDSCH with DCI information");
  
  // Configure PDSCH for MBS decoding
  srsran_ue_pdsch_nr_cfg_t pdsch_cfg = {};
  pdsch_cfg.rnti = mbs_cfg.g_rnti;
  pdsch_cfg.grant = last_dci_dl; // Use DCI grant information
  
  // Allocate transport block buffer
  uint8_t* tb_buffer = (uint8_t*)malloc(SRSRAN_MAX_TB_SIZE_NR);
  if (!tb_buffer) {
    logger.error("Failed to allocate TB buffer");
    return false;
  }
  
  // Decode PDSCH transport block
  srsran_ue_pdsch_nr_result_t pdsch_result = {};
  int ret = srsran_ue_pdsch_nr_decode(&ue_pdsch, &pdsch_cfg, &last_dci_dl, 
                                      buffer, tb_buffer, &pdsch_result);
  
  if (ret == SRSRAN_SUCCESS && pdsch_result.tb[0].crc) {
    uint32_t tb_len = pdsch_result.tb[0].tbs / 8; // Convert bits to bytes
    
    logger.debug("Successfully decoded MBS TB: size=%d bytes, MCS=%d", 
                 tb_len, last_dci_dl.mcs);
    
    // Forward decoded transport block to MAC
    if (mac_ptr && tb_len > 0) {
      mac_ptr->mbs_tb_decoded(mbs_cfg.session_id, tb_buffer, tb_len);
    }
    
    // Update metrics
    metrics.mbs_pdsch_decoded++;
    metrics.mbs_tb_size_avg = (metrics.mbs_tb_size_avg * 0.9) + (tb_len * 0.1);
    metrics.mbs_mcs_avg = (metrics.mbs_mcs_avg * 0.9) + (last_dci_dl.mcs * 0.1);
    
    free(tb_buffer);
    dci_received = false; // Reset for next subframe
    return true;
  } else {
    logger.debug("Failed to decode MBS PDSCH: CRC=%s", 
                 pdsch_result.tb[0].crc ? "OK" : "FAIL");
    
    // Update error metrics
    metrics.mbs_pdsch_errors++;
  }
  
  free(tb_buffer);
  dci_received = false; // Reset for next subframe
  return false;
}

phy_mbs::phy_mbs_metrics_t phy_mbs::get_metrics()
{
  metrics.tti = tti_count;
  return metrics;
}

void phy_mbs::reset_metrics()
{
  memset(&metrics, 0, sizeof(metrics));
}

void phy_mbs::update_metrics()
{
  // Update metrics periodically
  if (tti_count % 1000 == 0) { // Every 1000 TTIs (1 second)
    auto current_metrics = get_metrics();
    
    if (mbs_configured) {
      logger.info("PHY MBS Metrics: PDSCH_decoded=%d, TTI=%d",
                  current_metrics.mbs_pdsch_decoded, current_metrics.tti);
    }
  }
}

} // namespace srsue_mbs
