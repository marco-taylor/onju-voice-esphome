"""Keep one explicitly selected Template Number in the configuration section."""
from homeassistant.core import callback
from homeassistant.helpers import entity_registry as er
from homeassistant.helpers.entity import EntityCategory

DOMAIN = "onju_entity_category"


def matching_entry(registry, data):
    entity_id = registry.async_get_entity_id("number", "template", data["unique_id"])
    entity = registry.async_get(entity_id) if entity_id else None
    if entity and entity.id == data["registry_id"] and entity.device_id == data["device_id"]:
        return entity
    return None


async def async_setup_entry(hass, entry):
    registry = er.async_get(hass)
    original = EntityCategory(entry.data["original_category"]) if entry.data.get("original_category") else None

    @callback
    def apply():
        entity = matching_entry(registry, entry.data)
        if entity and entity.entity_category != EntityCategory.CONFIG:
            registry.async_update_entity(entity.entity_id, entity_category=EntityCategory.CONFIG)

    @callback
    def registry_changed(event):
        entity = matching_entry(registry, entry.data)
        if entity and event.data.get("entity_id") in (entity.entity_id, entry.data["entity_id"]):
            apply()

    unsubscribe = hass.bus.async_listen(er.EVENT_ENTITY_REGISTRY_UPDATED, registry_changed)

    @callback
    def restore():
        unsubscribe()
        entity = matching_entry(registry, entry.data)
        if entity and entity.entity_category == EntityCategory.CONFIG:
            registry.async_update_entity(entity.entity_id, entity_category=original)

    entry.async_on_unload(restore)
    apply()
    return True


async def async_unload_entry(hass, entry):
    return True
