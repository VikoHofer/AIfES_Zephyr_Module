/*
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * AIfES on Zephyr: train a 2-3-1 network on XOR, run inference, then freeze
 * the first layer and check that only the output layer keeps learning.
 * All memory is static, no heap is used.
 */
#include <zephyr/kernel.h>
#include <stdlib.h>
#include <string.h>
#include <aifes.h>
#if defined(CONFIG_AIFES_CMSIS_F32)
#include <aifes_cmsis.h>
/* Dense layers with CMSIS-DSP matrix multiplication */
#define DENSE_F32(layer, input) ailayer_dense_f32_cmsis(layer, input)
#else
#define DENSE_F32(layer, input) ailayer_dense_f32_default(layer, input)
#endif

static float input_data[4 * 2] = {0, 0, 0, 1, 1, 0, 1, 1};
static float target_data[4] = {0, 1, 1, 0};
static float output_data[4];

static uint8_t parameter_memory[256] __aligned(8);
static uint8_t training_memory[1024] __aligned(8);

/* printk without CONFIG_CBPRINTF_FP_SUPPORT: print floats as fixed point */
static void print_float(const char *label, float v)
{
	long m = (long)(v * 1000.0f + (v < 0 ? -0.5f : 0.5f));
	unsigned long a = m < 0 ? -m : m;

	printk("%s%s%lu.%03lu", label, m < 0 ? "-" : "", a / 1000, a % 1000);
}

int main(void)
{
	/* Data: 4 samples with 2 inputs and 1 target each */
	uint16_t in_shape[] = {4, 2};
	uint16_t out_shape[] = {4, 1};
	aitensor_t input_tensor = AITENSOR_2D_F32(in_shape, input_data);
	aitensor_t target_tensor = AITENSOR_2D_F32(out_shape, target_data);
	aitensor_t output_tensor = AITENSOR_2D_F32(out_shape, output_data);

	/* Model: input(2) -> dense(3) -> sigmoid -> dense(1) -> sigmoid */
	uint16_t input_layer_shape[] = {1, 2};
	ailayer_input_f32_t input_layer = AILAYER_INPUT_F32_A(2, input_layer_shape);
	ailayer_dense_f32_t dense_1 = AILAYER_DENSE_F32_A(3);
	ailayer_sigmoid_f32_t sigmoid_1 = AILAYER_SIGMOID_F32_A();
	ailayer_dense_f32_t dense_2 = AILAYER_DENSE_F32_A(1);
	ailayer_sigmoid_f32_t sigmoid_2 = AILAYER_SIGMOID_F32_A();
	ailoss_mse_t mse_loss;

	aimodel_t model;
	ailayer_t *x;

	model.input_layer = ailayer_input_f32_default(&input_layer);
	x = DENSE_F32(&dense_1, model.input_layer);
	x = ailayer_sigmoid_f32_default(&sigmoid_1, x);
	x = DENSE_F32(&dense_2, x);
	x = ailayer_sigmoid_f32_default(&sigmoid_2, x);
	model.output_layer = x;
	model.loss = ailoss_mse_f32_default(&mse_loss, model.output_layer);
	aialgo_compile_model(&model);

	printk("AIfES on Zephyr (%s)\n", CONFIG_BOARD_TARGET);

	/* Parameters (weights and biases) */
	uint32_t param_size = aialgo_sizeof_parameter_memory(&model);

	printk("parameter memory: %u bytes\n", param_size);
	if (param_size > sizeof(parameter_memory)) {
		printk("parameter_memory too small\n");
		return 0;
	}
	aialgo_distribute_parameter_memory(&model, parameter_memory, param_size);

	srand(42);
	aimath_f32_default_init_glorot_uniform(&dense_1.weights);
	aimath_f32_default_init_zeros(&dense_1.bias);
	aimath_f32_default_init_glorot_uniform(&dense_2.weights);
	aimath_f32_default_init_zeros(&dense_2.bias);

	/* Optimizer and training memory (gradients, optimizer state, activations) */
	aiopti_adam_f32_t adam = AIOPTI_ADAM_F32(0.1f, 0.9f, 0.999f, 1e-7f);
	aiopti_t *optimizer = aiopti_adam_f32_default(&adam);
	uint32_t train_size = aialgo_sizeof_training_memory(&model, optimizer);

	printk("training memory: %u bytes\n", train_size);
	if (train_size > sizeof(training_memory)) {
		printk("training_memory too small\n");
		return 0;
	}
	aialgo_schedule_training_memory(&model, optimizer, training_memory, train_size);
	aialgo_init_model_for_training(&model, optimizer);

	/* Training */
	float loss;

	for (int epoch = 0; epoch < 300; epoch++) {
		aialgo_train_model(&model, &input_tensor, &target_tensor, optimizer, 4);
		if (epoch % 100 == 0) {
			aialgo_calc_loss_model_f32(&model, &input_tensor, &target_tensor, &loss);
			printk("epoch %3d", epoch);
			print_float("  loss ", loss);
			printk("\n");
		}
	}
	aialgo_calc_loss_model_f32(&model, &input_tensor, &target_tensor, &loss);
	print_float("final loss ", loss);
	printk("\n");

	/* Inference */
	aialgo_inference_model(&model, &input_tensor, &output_tensor);
	for (int i = 0; i < 4; i++) {
		printk("in %d %d  target %d", (int)input_data[2 * i], (int)input_data[2 * i + 1],
		       (int)target_data[i]);
		print_float("  out ", output_data[i]);
		printk("\n");
	}

	/* Transfer learning style: freeze dense_1, train only dense_2 */
	AILAYER_SETTINGS_SET(dense_1.base.settings, 0b1, AILAYER_SETTINGS_TRAINABLE, FALSE);

	float w1_before[6], w2_before[3];

	memcpy(w1_before, dense_1.weights.data, sizeof(w1_before));
	memcpy(w2_before, dense_2.weights.data, sizeof(w2_before));
	for (int epoch = 0; epoch < 20; epoch++) {
		aialgo_train_model(&model, &input_tensor, &target_tensor, optimizer, 4);
	}
	bool w1_changed = memcmp(w1_before, dense_1.weights.data, sizeof(w1_before)) != 0;
	bool w2_changed = memcmp(w2_before, dense_2.weights.data, sizeof(w2_before)) != 0;

	printk("freeze test: dense_1 %s, dense_2 %s\n", w1_changed ? "CHANGED" : "unchanged",
	       w2_changed ? "changed" : "UNCHANGED");

	if (loss < 0.05f && !w1_changed && w2_changed) {
		printk("XOR training: PASS\n");
	} else {
		printk("XOR training: FAIL\n");
	}
	return 0;
}
