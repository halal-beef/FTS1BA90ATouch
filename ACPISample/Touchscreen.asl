Device (TSP0)
{
    Name (_HID, "FTSA90A")
    Name (_UID, Zero)

    Name (_CRS, ResourceTemplate ()
    {
        I2cSerialBus (
            0x49,
            ControllerInitiated,
            400000,
            AddressingMode7Bit,
            FTS_I2C_CONTROLLER,
            0,
            ResourceConsumer,
            ,
        )

        GpioInt (Level, ActiveLow, Exclusive, PullNone, 0,
            FTS_GPIO_CONTROLLER, 0, ResourceConsumer, , )
        {
            FTS_INTERRUPT_PIN
        }

        GpioIo (Exclusive, PullNone, 0, 0, IoRestrictionOutputOnly,
            FTS_POWER_GPIO_CONTROLLER, 0, ResourceConsumer, , )
        {
            FTS_DVDD_ENABLE_PIN
        }

        GpioIo (Exclusive, PullNone, 0, 0, IoRestrictionOutputOnly,
            FTS_POWER_GPIO_CONTROLLER, 0, ResourceConsumer, , )
        {
            FTS_AVDD_ENABLE_PIN
        }
    })
}
