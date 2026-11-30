/*
 * Copyright (c) 2012-2014 Wind River Systems, Inc.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>

#include "ModBusTasks.h"

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>

#include <zephyr/drivers/gpio.h>


BUILD_ASSERT(CONFIG_APP_LAMP_FULL_ON_TIME_MS >=
             2 * CONFIG_APP_BUS_POLL_INTERVAL_MS, "...");
BUILD_ASSERT(CONFIG_APP_LAMP_DIM_ON_TIME_MS >=
             2 * CONFIG_APP_BUS_POLL_INTERVAL_MS, "...");

static const struct gpio_dt_spec load_switch = 
    GPIO_DT_SPEC_GET_OR(DT_NODELABEL(load_switch), gpios, {0});




static k_work_q my_modbus_work_q;
static K_KERNEL_STACK_DEFINE(my_modbus_stack, CONFIG_MODBUS_STACK_SIZE);
CModbusTasks g_modbus;

static int init_wq(void)
{
	k_work_queue_init(&my_modbus_work_q);
	k_work_queue_start(&my_modbus_work_q, my_modbus_stack, K_KERNEL_STACK_SIZEOF(my_modbus_stack),
			   CONFIG_SYSTEM_WORKQUEUE_PRIORITY, NULL);
	k_thread_name_set(my_modbus_work_q.thread_id, "my_modbus_work_q");

	return 0;
}

extern "C" void modbus_timer_handler(struct k_timer *dummy)
{
    // Из прерывания таймера просто кидаем "вагончик" в нашу очередь
    g_modbus.Submit(my_modbus_work_q);
}

// 2. Создаем сам таймер и привязываем его к этой функции
K_TIMER_DEFINE(my_modbus_timer, modbus_timer_handler, NULL);			 


SYS_INIT(init_wq, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT);

int main(void)
{

	int err;
	if (!gpio_is_ready_dt(&load_switch)) {
		printf("The load switch pin GPIO port is not ready.\n");
		return 0;
	}

	printf("Initializing pin with inactive level.\n");

	err = gpio_pin_configure_dt(&load_switch, GPIO_OUTPUT_INACTIVE);
	if (err != 0) {
		printf("Configuring GPIO pin failed: %d\n", err);
		return 0;
	}


	if (!g_modbus.modbus_init())
	{
		printk ("ERR: Cannot Init ModBus\n");
		return -1;
	}


    // Запускаем таймер!
    // Первый аргумент: через сколько стартануть первый раз (сразу)
    // Второй аргумент: с каким периодом повторять (ваш интервал)
    k_timer_start(&my_modbus_timer, 
                  K_MSEC(10), 
                  K_MSEC(CONFIG_APP_BUS_POLL_INTERVAL_MS));

	while (true)
	{
        gpio_port_set_bits_raw (load_switch.port, (gpio_port_pins_t)BIT(load_switch.pin));
        gpio_port_clear_bits_raw (load_switch.port, (gpio_port_pins_t)BIT(load_switch.pin));
	}

	return 0;
}
