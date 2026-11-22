/*
 * Copyright (c) 2012-2014 Wind River Systems, Inc.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/modbus/modbus.h>

#include <span>



#define MODBUS_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zephyr_modbus_serial)

int g_modbus_iface;
bool modbus_init()
{
    const char *name = DEVICE_DT_NAME(MODBUS_NODE);

    g_modbus_iface = modbus_iface_get_by_name(name);
    printk("Modbus interface: %s, index: %d\n", name, g_modbus_iface);

    if (g_modbus_iface < 0) return false;

    modbus_iface_param param = {};
    param.mode = MODBUS_MODE_RTU;
    param.rx_timeout = 500000;
    param.serial.baud = 19200;
    param.serial.parity = UART_CFG_PARITY_NONE;

    int ret = modbus_init_client(g_modbus_iface, param);
    printk("Modbus init: %d\n", ret);

	if (ret != 0)
	{
		 return false;
	}
	return true;
}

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

void process_lamp(lampStruct& ls,uint8_t sensors)
{
	switch (ls.state)
	{
		case lamp_state::fullShine:
			// Есть активные сенсоры
			if (sensors !=  0)
			{
				// Обновили время свечения
				ls.timeToFinish = 5000;
				// И вышли
				return;
			}
			if (ls.timeToFinish > 1000)
			{
				ls.timeToFinish -= 1000;
			} else
			{
				ls.state = lamp_state::halfShine;
				ls.timeToFinish = 2000;
				modbus_write_holding_reg (g_modbus_iface,3,0,700);
			}
		break;
		case lamp_state::halfShine:
			if (sensors !=  0)
			{
				ls.state = lamp_state::fullShine;
				//                !!!!
				ls.timeToFinish = 5000;
				modbus_write_holding_reg (g_modbus_iface,3,0,1000);
				// Всё, остальные сенсоры нас не волнуют! 
				// Мало того, больше ничего не делаем!
				return;
			}

			if (ls.timeToFinish > 1000)
			{
				ls.timeToFinish -= 1000;
			} else
			{
				ls.state = lamp_state::off;
				modbus_write_coil (g_modbus_iface,3,0,false);
			}
		break;
		case lamp_state::off:
			if (sensors !=  0)
			{
				ls.state = lamp_state::fullShine;
				//                !!!!
				ls.timeToFinish = 5000;
				// TODO Послать команду
				modbus_write_holding_reg (g_modbus_iface,3,0,1000);
				modbus_write_coil (g_modbus_iface,3,0,true);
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

int main(void)
{
	if (!modbus_init())
	{
		printk ("ERR: Cannot Init ModBus\n");
		return -1;
	}

	int err;
	uint16_t humidity;
	fanState prevState;
	fanState newState;
	while (true)
	{
		// Читаем датчик влажности
		err = modbus_read_input_regs (g_modbus_iface,2,1,&humidity,1);
		if (err == 0)
		{
			ProcessFan (humidity,newState);
			if ((newState.speed != prevState.speed) || (newState.coils != prevState.coils))
			{
				modbus_write_holding_reg (g_modbus_iface,1,0,newState.speed);
				modbus_write_coils (g_modbus_iface,1,0,&newState.coils,2);
				prevState = newState;
			}
		} else
		{
			printk ("Fan Err %d\n",err);
		}

		static lampStruct lamp1;
		uint8_t humanSensors;
		err = modbus_read_dinputs(g_modbus_iface, 4, 0, &humanSensors, 4);
		if (err == 0)
		{
			process_lamp (lamp1,humanSensors);
		} else
		{
			printk ("Lamp Err %d\n",err);
		}

		k_msleep (1000);
	}

	return 0;
}
