"""Stream presets: the ESPHome side. register_plugin() reads the id, version, tile memory and the screen's texts from
the manifest and translations/ beside this folder (docs/FIRMWARE_API.md). The two colours are selects of plugin.yaml."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import select, smart_display
from esphome.const import CONF_ID

DEPENDENCIES = ["smart_display", "select"]

CONF_NUMBER_COLOR = "number_color"
CONF_PLAYING_COLOR = "playing_color"

stream_presets_ns = cg.esphome_ns.namespace("stream_presets")
StreamPresets = stream_presets_ns.class_("StreamPresets", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(StreamPresets),
        cv.Required(CONF_NUMBER_COLOR): cv.use_id(select.Select),
        cv.Required(CONF_PLAYING_COLOR): cv.use_id(select.Select),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await smart_display.register_plugin(var, __file__)
    cg.add(var.set_number_color(await cg.get_variable(config[CONF_NUMBER_COLOR])))
    cg.add(var.set_playing_color(await cg.get_variable(config[CONF_PLAYING_COLOR])))
