/*
 * Copyright 2024 NXP
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/drivers/firmware/scmi/pinctrl.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <string.h>

DT_SCMI_PROTOCOL_DEFINE_NODEV(DT_INST(0, arm_scmi_pinctrl), NULL,
		SCMI_PIN_CONTROL_PROTOCOL_SUPPORTED_VERSION, NULL);

enum scmi_pinctrl_message {
	PINCTRL_PROTOCOL_ATTRIBUTES = 0x1,
	PINCTRL_ATTRIBUTES = 0x3,
	PINCTRL_LIST_ASSOCIATIONS = 0x4,
	PINCTRL_SETTINGS_GET = 0x5,
	PINCTRL_SETTINGS_CONFIGURE = 0x6,
	PINCTRL_REQUEST = 0x7,
	PINCTRL_RELEASE = 0x8,
	PINCTRL_NAME_GET = 0x9,
	PINCTRL_SET_PERMISSIONS = 0xa,
};

struct scmi_pinctrl_protocol_attributes_reply {
	int32_t status;
	uint32_t attributes_low;
	uint32_t attributes_high;
};

int scmi_pinctrl_protocol_attributes(struct scmi_pinctrl_protocol_attributes *attributes)
{
	struct scmi_pinctrl_protocol_attributes_reply reply_buffer;
	struct scmi_protocol *proto;
	struct scmi_message msg, reply;
	int ret;

	proto = &SCMI_PROTOCOL_NAME(SCMI_PROTOCOL_PINCTRL);

	if (!attributes) {
		return -EINVAL;
	}

	msg.hdr = SCMI_MESSAGE_HDR_MAKE(PINCTRL_PROTOCOL_ATTRIBUTES, SCMI_COMMAND, proto->id, 0x0);
	msg.len = 0;
	msg.content = NULL;

	reply.hdr = msg.hdr;
	reply.len = sizeof(reply_buffer);
	reply.content = &reply_buffer;

	ret = scmi_send_message(proto, &msg, &reply, false);
	if (ret < 0) {
		return ret;
	}

	if (reply_buffer.status != SCMI_SUCCESS) {
		return scmi_status_to_errno(reply_buffer.status);
	}

	attributes->num_pins = FIELD_GET(GENMASK(15, 0), reply_buffer.attributes_low);
	attributes->num_groups = FIELD_GET(GENMASK(31, 16), reply_buffer.attributes_low);
	attributes->num_functions = FIELD_GET(GENMASK(15, 0), reply_buffer.attributes_high);

	return 0;
}

/* PINCTRL_SETTINGS_GET attributes: return every configuration */
#define SCMI_PINCTRL_SETTINGS_GET_ALL 1U

struct scmi_pinctrl_settings_get_msg {
	uint32_t id;
	uint32_t attributes;
};

struct scmi_pinctrl_settings_get_reply {
	int32_t status;
	uint32_t function;
	uint32_t num_configs;
	struct scmi_pinctrl_config_pair configs[ARM_SCMI_PINCTRL_MAX_CONFIG_SIZE / 2];
};

int scmi_pinctrl_settings_get(uint32_t selector, uint32_t id, uint32_t *function,
			      struct scmi_pinctrl_config_pair *configs, uint32_t *num_configs)
{
	struct scmi_pinctrl_settings_get_reply reply_buffer;
	struct scmi_pinctrl_settings_get_msg tx;
	struct scmi_protocol *proto;
	struct scmi_message msg, reply;
	const size_t hdr_len = offsetof(struct scmi_pinctrl_settings_get_reply, configs);
	uint32_t count = 0;
	uint32_t returned, left, fitted;
	int ret;

	proto = &SCMI_PROTOCOL_NAME(SCMI_PROTOCOL_PINCTRL);

	if (!function || !configs || !num_configs || (selector > SCMI_PINCTRL_SELECTOR_GROUP)) {
		return -EINVAL;
	}

	do {
		/* skip_configs is 8 bits wide */
		if (count > UINT8_MAX) {
			return -ENOSPC;
		}

		tx.id = id;
		tx.attributes = FIELD_PREP(GENMASK(19, 18), SCMI_PINCTRL_SETTINGS_GET_ALL) |
				FIELD_PREP(GENMASK(17, 16), selector) |
				FIELD_PREP(GENMASK(15, 8), count);

		msg.hdr = SCMI_MESSAGE_HDR_MAKE(PINCTRL_SETTINGS_GET, SCMI_COMMAND, proto->id, 0x0);
		msg.len = sizeof(tx);
		msg.content = &tx;

		reply.hdr = msg.hdr;
		reply.len = sizeof(reply_buffer);
		reply.content = &reply_buffer;

		ret = scmi_send_message(proto, &msg, &reply, false);
		if (ret < 0) {
			return ret;
		}

		if (reply_buffer.status != SCMI_SUCCESS) {
			return scmi_status_to_errno(reply_buffer.status);
		}

		if (reply.len < hdr_len) {
			return -EPROTO;
		}

		/* configurations past the end of the buffer are fetched by the next call */
		returned = FIELD_GET(GENMASK(7, 0), reply_buffer.num_configs);
		fitted = MIN(returned, (reply.len - hdr_len) / sizeof(configs[0]));
		left = FIELD_GET(GENMASK(31, 24), reply_buffer.num_configs) + returned - fitted;

		if ((fitted == 0U) && (left > 0U)) {
			return -EPROTO;
		}

		if ((count + fitted) > *num_configs) {
			return -ENOSPC;
		}

		memcpy(&configs[count], reply_buffer.configs, fitted * sizeof(configs[0]));
		count += fitted;
		*function = reply_buffer.function;
	} while (left > 0U);

	*num_configs = count;

	return 0;
}

int scmi_pinctrl_settings_configure(struct scmi_pinctrl_settings *settings)
{
	struct scmi_protocol *proto;
	struct scmi_message msg, reply;
	uint32_t config_num;
	int32_t status, ret;

	proto = &SCMI_PROTOCOL_NAME(SCMI_PROTOCOL_PINCTRL);

	/* input validation */
	if (!settings) {
		return -EINVAL;
	}

	if (!proto) {
		return -EINVAL;
	}

	if (proto->id != SCMI_PROTOCOL_PINCTRL) {
		return -EINVAL;
	}

	config_num = SCMI_PINCTRL_ATTRIBUTES_CONFIG_NUM(settings->attributes);

	if (config_num == 0U && SCMI_PINCTRL_ATTRIBUTES_FID_VALID(settings->attributes) == 0U) {
		return -EINVAL;
	}

	if ((config_num * 2) > ARM_SCMI_PINCTRL_MAX_CONFIG_SIZE) {
		return -EINVAL;
	}

	msg.hdr = SCMI_MESSAGE_HDR_MAKE(PINCTRL_SETTINGS_CONFIGURE,
					SCMI_COMMAND, proto->id, 0x0);
	msg.len = sizeof(*settings) -
		(ARM_SCMI_PINCTRL_MAX_CONFIG_SIZE - config_num * 2) * 4;
	msg.content = settings;

	reply.hdr = msg.hdr;
	reply.len = sizeof(status);
	reply.content = &status;

	ret = scmi_send_message(proto, &msg, &reply, false);
	if (ret < 0) {
		return ret;
	}

	return scmi_status_to_errno(status);
}
