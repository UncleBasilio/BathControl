#pragma once
#include <stdio.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/modbus/modbus.h>

class CModbusTasks
{
#define MODBUS_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zephyr_modbus_serial)

    int m_modbus_iface;
    k_work m_modbus_work;


    enum class  lamp_state 
    {
        fullShine,
        halfShine,
        off
    };

    struct lampStruct
    {
        lamp_state state = lamp_state::off;
        uint32_t   timeToFinish;
    };

    struct fanState
    {
        union
        {
            struct {
                uint8_t silentFanEnabled : 1;
                uint8_t noisyFanEnabled : 1;
            };
            uint8_t coils = 0;
        };
        uint16_t speed = 0xffff;
    };

    fanState m_prevState;
	fanState m_newState;
	lampStruct m_lamp1;


    void process_lamp(lampStruct& ls,uint8_t sensors)
    {
        switch (ls.state)
        {
            case lamp_state::fullShine:
                // Есть активные сенсоры
                if (sensors !=  0)
                {
                    // Обновили время свечения
                    ls.timeToFinish = CONFIG_APP_LAMP_FULL_ON_TIME_MS;
                    // И вышли
                    return;
                }
                if (ls.timeToFinish > CONFIG_APP_BUS_POLL_INTERVAL_MS)
                {
                    ls.timeToFinish -= CONFIG_APP_BUS_POLL_INTERVAL_MS;
                } else
                {
                    ls.state = lamp_state::halfShine;
                    ls.timeToFinish = CONFIG_APP_LAMP_DIM_ON_TIME_MS;
                    modbus_write_holding_reg (m_modbus_iface,CONFIG_APP_MODBUS_LIGHT_SLAVE_ADDR,CONFIG_APP_MODBUS_LIGHT_BRIGHTNESS_HOLDING_REG,700);
                }
            break;
            case lamp_state::halfShine:
                if (sensors !=  0)
                {
                    ls.state = lamp_state::fullShine;
                    ls.timeToFinish = CONFIG_APP_LAMP_FULL_ON_TIME_MS;
                    modbus_write_holding_reg (m_modbus_iface,CONFIG_APP_MODBUS_LIGHT_SLAVE_ADDR,CONFIG_APP_MODBUS_LIGHT_BRIGHTNESS_HOLDING_REG,1000);
                    // Всё, остальные сенсоры нас не волнуют! 
                    // Мало того, больше ничего не делаем!
                    return;
                }

                if (ls.timeToFinish > CONFIG_APP_BUS_POLL_INTERVAL_MS)
                {
                    ls.timeToFinish -= CONFIG_APP_BUS_POLL_INTERVAL_MS;
                } else
                {
                    ls.state = lamp_state::off;
                    modbus_write_coil (m_modbus_iface,CONFIG_APP_MODBUS_LIGHT_SLAVE_ADDR,CONFIG_APP_MODBUS_LIGHT_LAMP_COIL_ADDR,false);
                }
            break;
            case lamp_state::off:
                if (sensors !=  0)
                {
                    ls.state = lamp_state::fullShine;
                    ls.timeToFinish = CONFIG_APP_LAMP_FULL_ON_TIME_MS;
                    // TODO Послать команду
                    modbus_write_holding_reg (m_modbus_iface,CONFIG_APP_MODBUS_LIGHT_SLAVE_ADDR,CONFIG_APP_MODBUS_LIGHT_BRIGHTNESS_HOLDING_REG,1000);
                    modbus_write_coil (m_modbus_iface,CONFIG_APP_MODBUS_LIGHT_SLAVE_ADDR,CONFIG_APP_MODBUS_LIGHT_LAMP_COIL_ADDR,true);
                    // Всё, остальные сенсоры нас не волнуют!
                    break;
                }
            break;
        }
    }

    void ProcessFan (uint16_t humidity,fanState& newState)
    {
        if (humidity<=200)
        {
            newState.silentFanEnabled = 0;
            newState.noisyFanEnabled = 0;
            newState.speed = 0;
        } else if (humidity<=500)
        {
            newState.silentFanEnabled = 1;
            newState.noisyFanEnabled = 0;
            newState.speed = (1000 * humidity)/500;
        } else
        {
            newState.silentFanEnabled = 1;
            newState.noisyFanEnabled = 1;
            newState.speed = (1000 * humidity)/1000;
        }
    }
    // Приватный статический обработчик. Экземпляр получаем через CONTAINER_OF.
    // Все поля класса приватные -> класс "простой" (standard layout),
    // offsetof внутри CONTAINER_OF легален, #pragma больше не нужна.
    static void Step(k_work *work)
    {
		int err;
		uint16_t humidity;
        CModbusTasks* pClass = CONTAINER_OF (work, CModbusTasks, m_modbus_work);
		// Читаем датчик влажности
		err = modbus_read_input_regs (pClass->m_modbus_iface,CONFIG_APP_MODBUS_AIR_SLAVE_ADDR,1,&humidity,1);
		if (err == 0)
		{
			pClass->ProcessFan (humidity,pClass->m_newState);
			if ((pClass->m_newState.speed != pClass->m_prevState.speed) || (pClass->m_newState.coils != pClass->m_prevState.coils))
			{
				modbus_write_holding_reg (pClass->m_modbus_iface,CONFIG_APP_MODBUS_FAN_SLAVE_ADDR,CONFIG_APP_MODBUS_FAN_SPEED_HOLDING_REG,pClass->m_newState.speed);
				modbus_write_coils (pClass->m_modbus_iface,CONFIG_APP_MODBUS_FAN_SLAVE_ADDR,CONFIG_APP_MODBUS_FAN_QUIET_COIL_ADDR,&pClass->m_newState.coils,2);
				pClass->m_prevState = pClass->m_newState;
			}
		} else
		{
			printk ("Fan Err %d\n",err);
		}

		uint8_t humanSensors;
		err = modbus_read_dinputs(pClass->m_modbus_iface, CONFIG_APP_MODBUS_PRESENCE_SLAVE_ADDR, CONFIG_APP_MODBUS_PRESENCE_FIRST_DISCRETE_ADDR, &humanSensors, CONFIG_APP_MODBUS_PRESENCE_SENSOR_COUNT);
		if (err == 0)
		{
			pClass->process_lamp (pClass->m_lamp1,humanSensors);
		} else
		{
			printk ("Lamp Err %d\n",err);
		}
    }
    public:
    bool modbus_init()
    {
        const char *name = DEVICE_DT_NAME(MODBUS_NODE);

        m_modbus_iface = modbus_iface_get_by_name(name);
        printk("Modbus interface: %s, index: %d\n", name, m_modbus_iface);

        if (m_modbus_iface < 0) return false;

        modbus_iface_param param = {};
        param.mode = MODBUS_MODE_RTU;
        param.rx_timeout = 500000;
        param.serial.baud = 19200;
        param.serial.parity = UART_CFG_PARITY_NONE;

        int ret = modbus_init_client(m_modbus_iface, param);
        printk("Modbus init: %d\n", ret);

        if (ret != 0)
        {
            return false;
        }

        // Привязываем "вагончик" к нашему приватному обработчику
        k_work_init(&m_modbus_work, &CModbusTasks::Step);

        return true;
    }
    void Submit(k_work_q& modbus_work_q)
    {
        k_work_submit_to_queue(&modbus_work_q, &m_modbus_work);
    }


};