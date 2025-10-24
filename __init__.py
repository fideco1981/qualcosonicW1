import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import pn532_i2c
from esphome.const import CONF_ID

# Avhengigheter: krever i2c og pn532_i2c
DEPENDENCIES = ["i2c", "pn532_i2c"]
AUTO_LOAD = ["sensor", "text_sensor"] # Last automatisk sensor-plattformene

# Lag namespace for C++ koden
qalcosonic_nfcv_ns = cg.esphome_ns.namespace("qalcosonic_nfcv") # Fjernet "my_"
# Definer C++ klassenavnet fra .h-filen
MyQalcosonicNFCV = qalcosonic_nfcv_ns.class_("MyQalcosonicNFCV", cg.Component, pn532_i2c.PN532Listener) # Bruker nytt ns-navn

# Konfigurasjonsskjema (minimalt her, mer i sensor.py)
CONFIG_SCHEMA = cv.Schema({
    cv.GenerateID(): cv.declare_id(MyQalcosonicNFCV),
    # Vi trenger IDen til PN532-komponenten for å registrere listener
    cv.Required("pn532_i2c_id"): cv.use_id(pn532_i2c.PN532I2C),
}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    # Opprett C++ instans
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    # Finn PN532 komponenten
    pn532 = await cg.get_variable(config["pn532_i2c_id"])
    # Registrer vår C++ klasse som listener hos PN532
    cg.add(pn532.register_listener(var))