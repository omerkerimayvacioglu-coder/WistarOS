#include "../include/driver.h"
#include "../include/debug.h"

#define DRIVER_MAX 16

static const struct wistar_driver *registered_drivers[DRIVER_MAX];
static uint8_t registered_count;

void driver_framework_init(void)
{
    registered_count = 0;
    for (uint8_t i = 0; i < DRIVER_MAX; ++i) {
        registered_drivers[i] = 0;
    }
}

uint8_t driver_register(const struct wistar_driver *driver)
{
    if (!driver || !driver->name || !driver->init || registered_count >= DRIVER_MAX) {
        return 0;
    }

    /* OS adı kontrolü - WistarOS için yazıldığını doğrula */
    if (driver->os_name && driver->os_name[0] != '\0') {
        const char *os = driver->os_name;
        const char *expected = "WistarOS";
        uint8_t match = 1;
        const char *a = os;
        const char *b = expected;
        while (*a && *b) {
            if (*a != *b) {
                match = 0;
                break;
            }
            a++;
            b++;
        }
        if (*a != *b) {
            match = 0;
        }
        if (!match) {
            debug_write("driver: WARNING - driver '");
            debug_write(driver->name);
            debug_write("' is not for WistarOS (found: '");
            debug_write(os);
            debug_write("')\n");
        }
    }

    registered_drivers[registered_count++] = driver;
    debug_write("driver: registered ");
    debug_write(driver->name);
    debug_write(" (type=");
    debug_write(driver_type_to_string(driver->type));
    debug_write(", v");
    debug_write_hex8(driver->version.major);
    debug_write(".");
    debug_write_hex8(driver->version.minor);
    debug_write(".");
    debug_write_hex8(driver->version.patch);
    debug_write(")\n");
    return 1;
}

uint8_t driver_init_all(void)
{
    uint8_t initialized = 0;
    debug_write("driver: init_all - starting, count=");
    debug_write_hex8(registered_count);
    debug_write("\n");

    for (uint8_t i = 0; i < registered_count; ++i) {
        struct wistar_driver *driver = (struct wistar_driver *)registered_drivers[i];
        debug_write("driver: init_all - initializing driver ");
        debug_write(driver->name);
        debug_write(" (index=");
        debug_write_hex8(i);
        debug_write(")\n");
        
        driver->state = WISTAR_DRIVER_STATE_INITIALIZING;
        
        if (driver->init()) {
            driver->state = WISTAR_DRIVER_STATE_RUNNING;
            initialized++;
            debug_write("driver: initialized ");
            debug_write(driver->name);
            debug_write("\n");
        } else {
            driver->state = WISTAR_DRIVER_STATE_ERROR;
            debug_write("driver: init failed ");
            debug_write(driver->name);
            debug_write("\n");
        }
    }

    debug_write("driver: init_all - complete, initialized=");
    debug_write_hex8(initialized);
    debug_write("\n");
    return initialized;
}

void driver_dispatch_irq(uint8_t irq)
{
    for (uint8_t i = 0; i < registered_count; ++i) {
        struct wistar_driver *driver = (struct wistar_driver *)registered_drivers[i];
        if (driver->irq == irq && driver->irq_handler) {
            driver->irq_handler();
        }
    }
}

uint8_t driver_count(void)
{
    return registered_count;
}

const char* driver_type_to_string(enum wistar_driver_type type)
{
    switch (type) {
        case WISTAR_DRIVER_UNKNOWN:  return "UNKNOWN";
        case WISTAR_DRIVER_KEYBOARD: return "KEYBOARD";
        case WISTAR_DRIVER_MOUSE:    return "MOUSE";
        case WISTAR_DRIVER_STORAGE: return "STORAGE";
        case WISTAR_DRIVER_NETWORK: return "NETWORK";
        case WISTAR_DRIVER_DISPLAY:  return "DISPLAY";
        case WISTAR_DRIVER_AUDIO:    return "AUDIO";
        case WISTAR_DRIVER_USB:      return "USB";
        default:                      return "INVALID";
    }
}

const char* driver_state_to_string(enum wistar_driver_state state)
{
    switch (state) {
        case WISTAR_DRIVER_STATE_UNINITIALIZED: return "UNINITIALIZED";
        case WISTAR_DRIVER_STATE_INITIALIZING:  return "INITIALIZING";
        case WISTAR_DRIVER_STATE_RUNNING:       return "RUNNING";
        case WISTAR_DRIVER_STATE_PAUSED:         return "PAUSED";
        case WISTAR_DRIVER_STATE_ERROR:          return "ERROR";
        case WISTAR_DRIVER_STATE_REMOVED:        return "REMOVED";
        default:                                  return "INVALID";
    }
}
