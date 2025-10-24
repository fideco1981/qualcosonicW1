import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor, text_sensor
from esphome.const import (
    CONF_ID,
    CONF_VOLUME,
    CONF_FLOW_RATE, # Bruker flow_rate istedenfor 'flow'
    CONF_TEMPERATURE,
    CONF_ERROR,
    DEVICE_CLASS_WATER,
    DEVICE_CLASS_TEMPERATURE,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_CUBIC_METERS,
    UNIT_CELSIUS,
    ICON_WATER,
    ICON_WAVES_ARROW_RIGHT,
    ICON_THERMOMETER,
    ICON_ALERT_CIRCLE_OUTLINE,
    ICON_INFORMATION_OUTLINE,
)

# Importer fra __init__.py
from . import MyQalcosonicNFCV, qalcosonic_nfcv_ns # Bruker nytt ns-navn

# Definer CONF_keys for de spesifikke sensorene vi vil ha
CONF_DEVICE_INFO = "device_info"
# Andre CONF_ kan defineres her hvis nødvendig (f.eks. CONF_ENERGY, CONF_POWER)

# Konfigurasjonsskjema for sensorene
CONFIG_SCHEMA = cv.Schema({
    # Krever IDen til hovedkomponenten vi lagde i __init__.py
    cv.GenerateID(): cv.use_id(MyQalcosonicNFCV),

    # Definer hver sensor som valgfri
    cv.Optional(CONF_VOLUME): sensor.sensor_schema(
        unit_of_measurement=UNIT_CUBIC_METERS,
        icon=ICON_WATER,
        accuracy_decimals=3,
        device_class=DEVICE_CLASS_WATER,
        state_class=STATE_CLASS_TOTAL_INCREASING,
    ),
    cv.Optional(CONF_FLOW_RATE): sensor.sensor_schema(
        unit_of_measurement="m³/h", # Eller "l/h" hvis M-Bus gir det
        icon=ICON_WAVES_ARROW_RIGHT,
        accuracy_decimals=3,
        # device_class=DEVICE_CLASS_WATER, # Finnes ingen device_class for flow rate
        state_class=STATE_CLASS_MEASUREMENT,
    ),
     cv.Optional(CONF_TEMPERATURE): sensor.sensor_schema(
        unit_of_measurement=UNIT_CELSIUS,
        icon=ICON_THERMOMETER,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_TEMPERATURE,
        state_class=STATE_CLASS_MEASUREMENT,
    ),
    cv.Optional(CONF_ERROR): text_sensor.text_sensor_schema(
        icon=ICON_ALERT_CIRCLE_OUTLINE,
    ),
    cv.Optional(CONF_DEVICE_INFO): text_sensor.text_sensor_schema(
        icon=ICON_INFORMATION_OUTLINE,
    ),
    # Legg til flere cv.Optional for andre sensorer (Energi, Effekt...)
})

async def to_code(config):
    # Hent hovedkomponenten (hub)
    hub = await cg.get_variable(config[CONF_ID])

    # Registrer hver sensor hvis den er definert i YAML
    if CONF_VOLUME in config:
        sens = await sensor.new_sensor(config[CONF_VOLUME])
        cg.add(hub.set_volume_sensor(sens)) # Trenger C++ metode set_volume_sensor
    if CONF_FLOW_RATE in config:
        sens = await sensor.new_sensor(config[CONF_FLOW_RATE])
        cg.add(hub.set_flow_sensor(sens)) # Trenger C++ metode set_flow_sensor
    if CONF_TEMPERATURE in config:
        sens = await sensor.new_sensor(config[CONF_TEMPERATURE])
        cg.add(hub.set_temperature_sensor(sens)) # Trenger C++ metode set_temperature_sensor
    if CONF_ERROR in config:
        sens = await text_sensor.new_text_sensor(config[CONF_ERROR])
        cg.add(hub.set_error_sensor(sens)) # Trenger C++ metode set_error_sensor
    if CONF_DEVICE_INFO in config:
        sens = await text_sensor.new_text_sensor(config[CONF_DEVICE_INFO])
        cg.add(hub.set_device_info_sensor(sens)) # Trenger C++ metode set_device_info_sensor
    # Legg til flere if for andre sensorer