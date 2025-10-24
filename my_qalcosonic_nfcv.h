#pragma once

// Mer spesifikke inkluderingsfiler
#include "esphome/core/component.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/pn532_i2c/pn532_i2c.h"
#include <vector>
#include <string>
#include <iomanip> // For std::setw, std::setfill
#include <cmath>   // For powf

// Bruk riktig namespace definert i __init__.py
namespace esphome {
namespace qalcosonic_nfcv {// Matcher namespace i Python

// Bruker using namespace inne i scopet for kortere kode
// using namespace esphome; // Unngå global using namespace
using esphome::Component; // Spesifiser nødvendige using
using esphome::sensor::Sensor;
using esphome::text_sensor::TextSensor;
using esphome::pn532_i2c::PN532Listener;
using esphome::pn532_i2c::PN532Tag;
using esphome::pn532_i2c::PN532TagProtocol;


[cite_start]// --- M-Bus Kommando-bytes fra .smali [cite: 30-47] ---
const std::vector<uint8_t> MBUS_CMD_GET_DATA1 = {0x10, 0x7B, 0xFE};
const std::vector<uint8_t> MBUS_CMD_GET_DATA2 = {0x10, 0x5B, 0xFE};
const std::vector<uint8_t> MBUS_CMD_SELECT_STD = {0x68, 0x04, 0x04, 0x68, 0x73, 0xFE, 0x50, 0x00};

// --- NFC-V Kommandoer fra .smali analyse ---
const uint8_t NFCV_CMD_READ_MESSAGE = 0xAC;
const uint8_t NFCV_CMD_WRITE_MESSAGE = 0xAA;
const uint8_t NFCV_CMD_READ_MESSAGE_LENGTH = 0xAB;

// --- Hjelpefunksjon for logging ---
std::string format_hex_pretty_log(const std::vector<uint8_t>& data) {
    std::stringstream ss;
    for (size_t i = 0; i < data.size(); ++i) {
        ss << "0x" << std::hex << std::setw(2) << std::setfill('0') << (int)data[i] << (i == data.size() - 1 ? "" : " ");
    }
    return ss.str();
}

// --- Hovedkomponent-klasse ---
class MyQalcosonicNFCV : public Component, public PN532Listener {
 public:
  // Sensor-pekere (Initialiseres til nullptr)
  Sensor *volume_sensor_{nullptr};
  Sensor *flow_sensor_{nullptr};
  Sensor *temperature_sensor_{nullptr};
  TextSensor *error_sensor_{nullptr};
  TextSensor *device_info_sensor_{nullptr};

  // --- SETTER-metoder kalt fra sensor.py ---
  void set_volume_sensor(Sensor *s) { this->volume_sensor_ = s; }
  void set_flow_sensor(Sensor *s) { this->flow_sensor_ = s; }
  void set_temperature_sensor(Sensor *s) { this->temperature_sensor_ = s; }
  void set_error_sensor(TextSensor *s) { this->error_sensor_ = s; }
  void set_device_info_sensor(TextSensor *s) { this->device_info_sensor_ = s; }

  // Flagg for å unngå å lese kontinuerlig
  bool tag_present_ = false;
  uint32_t last_read_time_ = 0;
  const uint32_t READ_INTERVAL_MS = 5000;

  // --- Standard ESPHome metoder ---
  void setup() override {
    ESP_LOGI("qalcosonic_nfcv", "MyQalcosonicNFCV Komponent satt opp.");
  }

  void loop() override { }

  void dump_config() override {
    ESP_LOGCONFIG("qalcosonic_nfcv", "MyQalcosonicNFCV Egendefinert Komponent:");
    LOG_SENSOR("  ", "Volum Sensor", this->volume_sensor_);
    LOG_SENSOR("  ", "Flow Sensor", this->flow_sensor_);
    LOG_SENSOR("  ", "Temperatur Sensor", this->temperature_sensor_);
    LOG_TEXT_SENSOR("  ", "Feilkode Sensor", this->error_sensor_);
    LOG_TEXT_SENSOR("  ", "Enhetsinfo Sensor", this->device_info_sensor_);
  }

  // --- PN532Listener metoder ---
  bool on_tag_found(PN532Tag &tag) override {
    if (tag.get_protocol() != PN532TagProtocol::ISO15693) {
      return false;
    }

    uint32_t now = millis();
    if (tag_present_ && (now - last_read_time_ < READ_INTERVAL_MS)) {
        return true;
    }

    ESP_LOGI("qalcosonic_nfcv", "ISO15693 Tag funnet! UID: %s", format_hex_pretty(tag.get_uid()).c_str());
    tag_present_ = true;
    last_read_time_ = now;

    // --- Start kommunikasjonssekvens ---
    ESP_LOGD("qalcosonic_nfcv", "Sender M-Bus SELECT...");
    auto select_response = send_mbus_command(tag, MBUS_CMD_SELECT_STD);

    delay(50);

    ESP_LOGD("qalcosonic_nfcv", "Sender M-Bus GET_DATA2...");
    auto data_response = send_mbus_command(tag, MBUS_CMD_GET_DATA2);

    if (!data_response.has_value()) {
      ESP_LOGW("qalcosonic_nfcv", "Feil ved mottak av GET_DATA2 svar.");
    } else {
      ESP_LOGD("qalcosonic_nfcv", "GET_DATA2 svar mottatt (rå): %s", format_hex_pretty_log(data_response.value()).c_str());
      if (data_response.value().empty() || data_response.value()[0] != 0x00) {
          ESP_LOGW("qalcosonic_nfcv", "NFC-V kommando returnerte feil status: 0x%02X", data_response.value().empty() ? -1 : data_response.value()[0]);
      } else {
          std::vector<uint8_t> mbus_payload(data_response.value().begin() + 1, data_response.value().end());
          parse_mbus_response(mbus_payload);
      }
    }
    return true;
  }

  void on_tag_removed() override {
    ESP_LOGI("qalcosonic_nfcv", "Tag fjernet.");
    tag_present_ = false;
  }

 public: // Gjør public for enkelhets skyld
  // --- Hjelpemetode for å sende M-Bus kommando via NFC-V ---
  optional<std::vector<uint8_t>> send_mbus_command(PN532Tag &tag, const std::vector<uint8_t>& mbus_payload) {

    // 1. Send M-Bus forespørsel med WRITE_MESSAGE (0xAA)
    std::vector<uint8_t> custom_write_payload;
    custom_write_payload.insert(custom_write_payload.end(), tag.get_uid().rbegin(), tag.get_uid().rend()); // UID (reversed?)
    custom_write_payload.push_back(0); // Block number/offset?
    custom_write_payload.insert(custom_write_payload.end(), mbus_payload.begin(), mbus_payload.end());

    ESP_LOGD("qalcosonic_nfcv", "Sender NFCV Custom 0xAA (Write)... Payload: %s", format_hex_pretty_log(custom_write_payload).c_str());
    auto write_response = tag.iso15693_custom_command(NFCV_CMD_WRITE_MESSAGE, custom_write_payload);

    if (!write_response.has_value()) {
        ESP_LOGW("qalcosonic_nfcv", "Feil under sending av WRITE_MESSAGE.");
        return {};
    }
    ESP_LOGD("qalcosonic_nfcv", "WRITE_MESSAGE svar: %s", format_hex_pretty_log(write_response.value()).c_str());
    if (write_response.value().empty() || write_response.value()[0] != 0x00) {
        ESP_LOGW("qalcosonic_nfcv", "WRITE_MESSAGE returnerte feil status: 0x%02X", write_response.value().empty() ? -1 : write_response.value()[0]);
    }

    delay(50);

    // 2. Les svarlengde med READ_MESSAGE_LENGTH (0xAB)
    std::vector<uint8_t> read_len_payload;
    read_len_payload.insert(read_len_payload.end(), tag.get_uid().rbegin(), tag.get_uid().rend());

    ESP_LOGD("qalcosonic_nfcv", "Sender NFCV Custom 0xAB (ReadLen)... Payload: %s", format_hex_pretty_log(read_len_payload).c_str());
    auto len_response = tag.iso15693_custom_command(NFCV_CMD_READ_MESSAGE_LENGTH, read_len_payload);

    if (!len_response.has_value()) { ESP_LOGW("qalcosonic_nfcv", "Feil under sending av READ_MESSAGE_LENGTH."); return {}; }
    ESP_LOGD("qalcosonic_nfcv", "READ_MESSAGE_LENGTH svar: %s", format_hex_pretty_log(len_response.value()).c_str());
    if (len_response.value().empty() || len_response.value()[0] != 0x00 || len_response.value().size() < 2) { ESP_LOGW("qalcosonic_nfcv", "READ_MESSAGE_LENGTH returnerte feil status/lengde."); return {}; }
    uint8_t message_length = len_response.value()[1];
    ESP_LOGD("qalcosonic_nfcv", "Forventet M-Bus svarlengde: %d bytes", message_length);
    if (message_length == 0) { ESP_LOGW("qalcosonic_nfcv", "Måleren rapporterer 0 bytes svarlengde."); return {}; }

    delay(50);

    // 3. Les selve meldingen med READ_MESSAGE (0xAC)
    std::vector<uint8_t> read_msg_payload;
    read_msg_payload.insert(read_msg_payload.end(), tag.get_uid().rbegin(), tag.get_uid().rend());
    read_msg_payload.push_back(0); // Start block/offset?
    read_msg_payload.push_back(message_length); // Antall bytes å lese

    ESP_LOGD("qalcosonic_nfcv", "Sender NFCV Custom 0xAC (ReadMsg)... Payload: %s", format_hex_pretty_log(read_msg_payload).c_str());
    auto read_response = tag.iso15693_custom_command(NFCV_CMD_READ_MESSAGE, read_msg_payload);

    // Returner HELE responsen (inkl. status byte) eller tom optional ved feil
    return read_response;
  }

  // --- Hjelpemetode for å parse M-Bus response ---
  void parse_mbus_response(const std::vector<uint8_t>& data) {
    ESP_LOGD("qalcosonic_nfcv", "Parser M-Bus data: %s", format_hex_pretty_log(data).c_str());

    if (data.size() < 10) { ESP_LOGW("qalcosonic_nfcv", "M-Bus data for kort (%d bytes)", data.size()); return; }
    if (data[0] != 0x68 || data[3] != 0x68 || data.back() != 0x16) { ESP_LOGW("qalcosonic_nfcv", "Ugyldig M-Bus rammeformat."); return; }
    uint8_t len1 = data[1]; uint8_t len2 = data[2];
    if (len1 != len2 || (len1 + 6) > data.size()) { ESP_LOGW("qalcosonic_nfcv", "Ugyldig M-Bus lengdefelt (L=%d, Size=%d)", len1, data.size()); return; }
    uint8_t calculated_cs = 0;
    for (size_t i = 4; i < (size_t)len1 + 4; ++i) { calculated_cs += data[i]; }
    if (calculated_cs != data[len1 + 4]) { ESP_LOGW("qalcosonic_nfcv", "Ugyldig M-Bus checksum"); return; }
    if (data.size() < 20) { ESP_LOGW("qalcosonic_nfcv", "M-Bus ramme for kort for headerparsing."); return; }

    uint8_t ci_field = data[6];
    uint32_t m_id = data[8] | (data[9] << 8) | (data[10] << 16) | (data[11] << 24);
    uint16_t m_manuf = data[12] | (data[13] << 8);
    uint8_t m_version = data[14];
    uint8_t m_medium = data[15];
    uint8_t m_status = data[17];

    std::string dev_info = "ID: " + std::to_string(m_id) + ", Manuf: " + std::to_string(m_manuf) + ", Ver: " + std::to_string(m_version) + ", Medium: " + std::to_string(m_medium) + ", Status: 0x" + format_hex_pretty({m_status});
    ESP_LOGI("qalcosonic_nfcv", "M-Bus Header Info: %s", dev_info.c_str());
    // *** nullptr sjekk ***
    if (this->device_info_sensor_ != nullptr && this->device_info_sensor_->get_state() != dev_info) {
        this->device_info_sensor_->publish_state(dev_info);
    }

    size_t pos = 20;
    while (pos < (size_t)len1 + 4) {
        uint8_t dif = data[pos++];
        uint8_t dife1 = 0, dife2 = 0, dife3 = 0;
        if (dif & 0x80) { if (pos >= (size_t)len1 + 4) break; dife1 = data[pos++];
            if (dife1 & 0x80) { if (pos >= (size_t)len1 + 4) break; dife2 = data[pos++];
                 if (dife2 & 0x80) { if (pos >= (size_t)len1 + 4) break; dife3 = data[pos++]; } } }
        if (pos >= (size_t)len1 + 4) break;
        uint8_t vif = data[pos++];
        uint8_t vife1 = 0;
        if (vif & 0x80) { if (pos >= (size_t)len1 + 4) break; vife1 = data[pos++]; }

        uint8_t data_len_code = dif & 0x0F;
        int data_len = 0;
        switch (data_len_code) {
            case 0x00: data_len = 0; break; case 0x01: case 0x09: data_len = 1; break; case 0x02: case 0x0A: case 0x59: case 0x62: data_len = 2; break;
            case 0x03: case 0x0B: data_len = 3; break; case 0x04: case 0x0C: case 0x34: data_len = 4; break; case 0x05: data_len = 4; break;
            case 0x06: case 0x0E: case 0x84: data_len = 6; break; case 0x07: data_len = 8; break;
            default: ESP_LOGW("qalcosonic_nfcv", "Ukjent DIF: 0x%02X", data_len_code); pos = data.size(); break;
        }
        if (data_len == 0) continue;
        if (pos + data_len > (size_t)len1 + 4) { ESP_LOGW("qalcosonic_nfcv", "M-Bus datalengde overskrider ramme"); break; }

        // --- Extract and interpret data ---

        // Volum (m³)
        if (((dif & 0x0F) == 0x04 || (dif & 0x0F) == 0x03) && (vif == 0x13 || vif == 0x03 || vif == 0x0B || vif == 0x1B || vif == 0x23 || vif == 0x2B)) {
             if (data_len >= 4) {
                int32_t raw_volume = data[pos] | (data[pos+1] << 8) | (data[pos+2] << 16) | (data[pos+3] << 24);
                float multiplier = 1.0f;
                if (vife1 >= 0x38 && vife1 <= 0x3E) { multiplier = powf(10.0f, (float)(vife1 & 0x07) - 3.0f ); }
                else if (vif == 0x03 || vif == 0x0B || vif == 0x1B || vif == 0x23 || vif == 0x2B) { multiplier = 0.001f; } // L -> m³
                float volume = raw_volume * multiplier;
                ESP_LOGD("qalcosonic_nfcv", "Funnet Volum: %.3f m³ (Raw: %d, Multi: %.4f, DIF:0x%02X, VIF:0x%02X, VIFE:0x%02X)", volume, raw_volume, multiplier, dif, vif, vife1);
                // *** nullptr sjekk ***
                if (this->volume_sensor_ != nullptr) this->volume_sensor_->publish_state(volume);
             }
        }
        // Flow (m³/h?)
        else if (((dif & 0x0F) == 0x02 || (dif & 0x0F) == 0x0A) && vif == 0x3B) {
            if (data_len >= 2) {
                int16_t raw_flow = data[pos] | (data[pos+1] << 8);
                float multiplier = 1.0f;
                if (vife1 >= 0x48 && vife1 <= 0x4E) { multiplier = powf(10.0f, (float)(vife1 & 0x07) - 6.0f ); } // L/h -> m³/h
                else if (vife1 >= 0x38 && vife1 <= 0x3E) { multiplier = powf(10.0f, (float)(vife1 & 0x07) - 3.0f ); } // m³/h
                else { multiplier = 0.001f; } // Gjetning
                float flow = raw_flow * multiplier;
                ESP_LOGD("qalcosonic_nfcv", "Funnet Flow: %.3f m³/h (Raw: %d, Multi: %.4f, DIF:0x%02X, VIF:0x%02X, VIFE:0x%02X)", flow, raw_flow, multiplier, dif, vif, vife1);
                // *** nullptr sjekk ***
                if (this->flow_sensor_ != nullptr) this->flow_sensor_->publish_state(flow);
            }
        }
        // Temperatur (°C)
        else if (((dif & 0x0F) == 0x02 || (dif & 0x0F) == 0x0A) && (vif == 0x59 || vif == 0x5D)) {
             if (data_len >= 2) {
                int16_t raw_temp = data[pos] | (data[pos+1] << 8);
                float multiplier = 0.1f;
                 if (vife1 >= 0x68 && vife1 <= 0x6C) { multiplier = powf(10.0f, (float)(vife1 & 0x07) - 3.0f ); }
                float temp = raw_temp * multiplier;
                ESP_LOGD("qalcosonic_nfcv", "Funnet Temperatur: %.1f °C (Raw: %d, Multi: %.2f, DIF:0x%02X, VIF:0x%02X, VIFE:0x%02X)", temp, raw_temp, multiplier, dif, vif, vife1);
                // *** nullptr sjekk ***
                if (this->temperature_sensor_ != nullptr) this->temperature_sensor_->publish_state(temp);
             }
        }
         // Error
         else if (dif == 0x34 && (vif & 0x0F) == 0x0D && vife1 == 0x17) {
            if (data_len >= 4) {
                 uint32_t error_code = data[pos] | (data[pos+1] << 8) | (data[pos+2] << 16) | (data[pos+3] << 24);
                 std::string error_str = "0x" + format_hex_pretty({(uint8_t)data[pos+3], (uint8_t)data[pos+2], (uint8_t)data[pos+1], (uint8_t)data[pos]});
                 ESP_LOGD("qalcosonic_nfcv", "Funnet Feilkode: %s (Raw: %u)", error_str.c_str(), error_code);
                 // *** nullptr sjekk ***
                 if (this->error_sensor_ != nullptr && this->error_sensor_->get_state() != error_str) {
                     this->error_sensor_->publish_state(error_str);
                 }
            }
         }
        // --- Legg til flere 'else if' ---

        pos += data_len;
    }
    ESP_LOGD("qalcosonic_nfcv", "M-Bus parsing ferdig.");
  } // End parse_mbus_response

}; // End class MyQalcosonicNFCV

} // End namespace my_qalcosonic_nfcv
} // End namespace esphome