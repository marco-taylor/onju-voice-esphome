"""Select the existing Template Number; do not create or replace any entity."""
import probatio as vol
from homeassistant import config_entries
from homeassistant.helpers import entity_registry as er, selector
from . import DOMAIN


class ConfigFlow(config_entries.ConfigFlow, domain=DOMAIN):
    VERSION = 1

    async def async_step_user(self, user_input=None):
        errors = {}
        if user_input is not None:
            entity = er.async_get(self.hass).async_get(user_input["entity_id"])
            if entity and entity.domain == "number" and entity.platform == "template" and entity.device_id:
                await self.async_set_unique_id(entity.id)
                self._abort_if_unique_id_configured()
                return self.async_create_entry(title="Onju Mikrofon-Gain: Konfiguration", data={
                    "entity_id": entity.entity_id, "registry_id": entity.id,
                    "device_id": entity.device_id, "unique_id": entity.unique_id,
                    "original_category": entity.entity_category.value if entity.entity_category else None,
                })
            errors["base"] = "invalid_entity"
        return self.async_show_form(step_id="user", data_schema=vol.Schema({
            vol.Required("entity_id"): selector.EntitySelector({"domain": "number", "integration": "template"})
        }), errors=errors)
