# AIfES for Zephyr

[AIfES](https://www.aifes.ai) (Artificial Intelligence for Embedded Systems) packaged as a
[Zephyr](https://zephyrproject.org) module.

AIfES is a pure C machine learning framework by
[Fraunhofer IMS](https://www.ims.fraunhofer.de). Unlike most embedded ML runtimes it can
**train on the device**, not only run inference:

* Dense (fully connected) networks and CNNs (Conv2D, MaxPool2D, BatchNorm, Reshape)
* Float32, Q31 and Q7 (int8) data types, quantization helpers
* Training with SGD or Adam, MSE and cross-entropy loss, freezing of layers
* No heap: you give AIfES static buffers, and it tells you how big they must be
* Optional CMSIS-DSP acceleration of dense layers on Cortex-M

This repository is a fork of
[AIfES for Arduino](https://github.com/Fraunhofer-IMS/AIfES_for_Arduino) (v2.2.1). It adds
the Zephyr build integration (Kconfig, CMake, `printk` output, CMSIS-DSP from Zephyr's
`cmsis-dsp` module) and drops the Arduino-specific parts. The library API is unchanged, so
the upstream API documentation and examples still apply.

> **License:** AIfES is licensed under the **GNU AGPL-3.0** (or a commercial license from
> Fraunhofer IMS). If you link this module into your firmware, the firmware must be
> distributed under AGPL-3.0 terms unless you have a commercial license. That is why this
> module lives outside the Zephyr tree. See [License](#license).

## Contents

- [Requirements](#requirements)
- [Adding the module to your project](#adding-the-module-to-your-project)
- [Quick start](#quick-start)
- [Configuration (Kconfig)](#configuration-kconfig)
- [CMSIS-DSP acceleration](#cmsis-dsp-acceleration)
- [Memory and stack](#memory-and-stack)
- [Sample](#sample)
- [API documentation](#api-documentation)
- [Differences from AIfES for Arduino](#differences-from-aifes-for-arduino)
- [License](#license)

## Requirements

* Zephyr 4.x (tested with v4.4.2 and v4.5.0, Zephyr SDK 1.0.1)
* Any architecture with a C compiler. CMSIS-DSP acceleration needs Cortex-M.

Tested targets:

| Board | Configuration | Result |
|---|---|---|
| `native_sim/native/64` | default, `AIFES_PRINTING` | sample runs, PASS |
| `qemu_cortex_m3` | default, `AIFES_CMSIS_F32` | sample runs, PASS |
| `nucleo_h7a3zi_q` | default, `AIFES_CMSIS_F32` | runs on hardware (training and inference benchmarks) |
| `frdm_mcxn947/mcxn947/cpu0` | `AIFES_CMSIS_F32`, `AIFES_CNN` | builds |

## Adding the module to your project

### Option 1: west manifest (recommended)

Add the module to your `west.yml` (the Zephyr manifest or your application's manifest):

```yaml
manifest:
  remotes:
    - name: aifes-zephyr
      url-base: https://github.com/VikoHofer
  projects:
    - name: aifes
      remote: aifes-zephyr
      repo-path: AIfES_Zephyr_Module
      revision: main          # better: pin a commit SHA or tag
      path: modules/lib/aifes
```

Then fetch it:

```bash
west update aifes
```

West registers the module automatically. Nothing else is needed in your `CMakeLists.txt`.

### Option 2: `ZEPHYR_EXTRA_MODULES`

Clone the repository anywhere:

```bash
git clone https://github.com/VikoHofer/AIfES_Zephyr_Module.git
```

Then point the build at it, either on the command line:

```bash
west build -b <board> my_app -- -DZEPHYR_EXTRA_MODULES=/path/to/AIfES_Zephyr_Module
```

or in your application's `CMakeLists.txt`, **before** `find_package(Zephyr)`:

```cmake
list(APPEND ZEPHYR_EXTRA_MODULES ${CMAKE_CURRENT_LIST_DIR}/../AIfES_Zephyr_Module)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
```

Git submodules work the same way: add the repository as a submodule of your application and
point `ZEPHYR_EXTRA_MODULES` at it.

## Quick start

`prj.conf`:

```ini
CONFIG_AIFES=y
CONFIG_MAIN_STACK_SIZE=4096
```

`src/main.c`: a 2-3-1 network trained on XOR:

```c
#include <zephyr/kernel.h>
#include <aifes.h>

static float x_data[4 * 2] = {0, 0, 0, 1, 1, 0, 1, 1};
static float y_data[4] = {0, 1, 1, 0};

static uint8_t param_mem[256] __aligned(8);
static uint8_t train_mem[1024] __aligned(8);

int main(void)
{
	uint16_t x_shape[] = {4, 2}, y_shape[] = {4, 1};
	aitensor_t x = AITENSOR_2D_F32(x_shape, x_data);
	aitensor_t y = AITENSOR_2D_F32(y_shape, y_data);

	/* 1. Define the layers */
	uint16_t in_shape[] = {1, 2};
	ailayer_input_f32_t input = AILAYER_INPUT_F32_A(2, in_shape);
	ailayer_dense_f32_t dense_1 = AILAYER_DENSE_F32_A(3);
	ailayer_sigmoid_f32_t act_1 = AILAYER_SIGMOID_F32_A();
	ailayer_dense_f32_t dense_2 = AILAYER_DENSE_F32_A(1);
	ailayer_sigmoid_f32_t act_2 = AILAYER_SIGMOID_F32_A();
	ailoss_mse_t loss;

	/* 2. Connect them into a model */
	aimodel_t model;
	ailayer_t *l;
	model.input_layer = ailayer_input_f32_default(&input);
	l = ailayer_dense_f32_default(&dense_1, model.input_layer);
	l = ailayer_sigmoid_f32_default(&act_1, l);
	l = ailayer_dense_f32_default(&dense_2, l);
	l = ailayer_sigmoid_f32_default(&act_2, l);
	model.output_layer = l;
	model.loss = ailoss_mse_f32_default(&loss, model.output_layer);
	aialgo_compile_model(&model);

	/* 3. Give it memory for the parameters and initialize them */
	uint32_t p_size = aialgo_sizeof_parameter_memory(&model);
	__ASSERT(p_size <= sizeof(param_mem), "param_mem too small");
	aialgo_distribute_parameter_memory(&model, param_mem, p_size);
	aimath_f32_default_init_glorot_uniform(&dense_1.weights);
	aimath_f32_default_init_zeros(&dense_1.bias);
	aimath_f32_default_init_glorot_uniform(&dense_2.weights);
	aimath_f32_default_init_zeros(&dense_2.bias);

	/* 4. Optimizer and training memory */
	aiopti_adam_f32_t adam = AIOPTI_ADAM_F32(0.1f, 0.9f, 0.999f, 1e-7f);
	aiopti_t *opti = aiopti_adam_f32_default(&adam);
	uint32_t t_size = aialgo_sizeof_training_memory(&model, opti);
	__ASSERT(t_size <= sizeof(train_mem), "train_mem too small");
	aialgo_schedule_training_memory(&model, opti, train_mem, t_size);
	aialgo_init_model_for_training(&model, opti);

	/* 5. Train (batch size 4) */
	for (int epoch = 0; epoch < 300; epoch++) {
		aialgo_train_model(&model, &x, &y, opti, 4);
	}

	/* 6. Inference */
	float out_data[4];
	aitensor_t out = AITENSOR_2D_F32(y_shape, out_data);
	aialgo_inference_model(&model, &x, &out);
	/* out_data is now close to {0, 1, 1, 0} */
	return 0;
}
```

For inference only, skip step 4. To run a model trained elsewhere (Keras, PyTorch), create
the layers with the `_M` macros, which take pointers to your weight arrays (for example
`AILAYER_DENSE_F32_M(3, weights, bias)`), and skip step 3 and 4. Weights declared `const`
stay in flash. The upstream
[Keras example](https://github.com/Fraunhofer-IMS/AIfES_for_Arduino/tree/main/examples/0_Universal/0_XOR_F32/4_XOR_F32_inference_keras)
shows the full flow.

## Configuration (Kconfig)

| Option | Default | Description |
|---|---|---|
| `CONFIG_AIFES` | n | Build the AIfES library. |
| `CONFIG_AIFES_CNN` | y | Conv2D, MaxPool2D, BatchNorm, Reshape layers. Disable for dense-only models to save flash. |
| `CONFIG_AIFES_CMSIS_F32` | n | f32 dense layers with CMSIS-DSP (Cortex-M only), see below. |
| `CONFIG_AIFES_PRINTING` | n | AIfES log and error messages and `aialgo_print_model_structure()` via `printk`. Needs `CONFIG_PRINTK`. |
| `CONFIG_AIFES_SHAPE_CHECKS` | y | Check tensor shapes before math operations. Disable after debugging to save flash and time. |
| `CONFIG_AIFES_GENERAL_CHECKS` | y | Additional runtime checks. |

With `CONFIG_AIFES_PRINTING`, floats are printed with three decimals. If
`CONFIG_CBPRINTF_FP_SUPPORT=y`, AIfES' own float format strings are used instead.

## CMSIS-DSP acceleration

```ini
CONFIG_AIFES_CMSIS_F32=y
```

This selects Zephyr's `cmsis-dsp` module (part of the default Zephyr manifest; if you use a
reduced manifest, make sure `cmsis-dsp` is included) and builds the `*_cmsis` f32 functions.

The option alone does **not** change your model. You must construct the dense layers with the
CMSIS variant:

```c
#include <aifes.h>
#include <aifes_cmsis.h>

l = ailayer_dense_f32_cmsis(&dense_1, model.input_layer);   /* instead of _default */
```

Notes:

* Only the forward pass (the `linear` matrix multiplication) uses CMSIS. The backward pass
  still uses the default C code, so training gets little faster. Inference from RAM was
  about 25 % faster on an STM32H7 for a 784-64-10 network.
* Q7/Q31 CMSIS-NN kernels (`aimath_q7_cmsis`) are not built by this module.

## Memory and stack

AIfES never calls `malloc`. You provide three kinds of memory, and AIfES tells you the sizes
it needs:

| Memory | Size query | Holds |
|---|---|---|
| Parameter memory | `aialgo_sizeof_parameter_memory()` | weights and biases |
| Inference memory | `aialgo_sizeof_inference_memory()` | intermediate results (inference only) |
| Training memory | `aialgo_sizeof_training_memory()` | gradients, optimizer state, activations |

Things to know for larger models:

* **Stack size.** Some AIfES functions use variable-length arrays on the stack. The SGD
  optimizer, for example, allocates a temporary buffer as large as the biggest parameter
  tensor. The thread that calls `aialgo_train_model()` needs a stack at least as large as
  your largest weight tensor plus some margin. A stack overflow typically shows up as a hard
  fault during the first training step. Enable `CONFIG_STACK_SENTINEL` or
  `CONFIG_MPU_STACK_GUARD` while developing.
* **Full training needs about 3x the parameter size.** Besides the gradients, the dense layer
  backward pass uses a temporary buffer of the same size as the weights.
* **Frozen layers still get gradient buffers.** Setting `AILAYER_SETTINGS_TRAINABLE` to
  `FALSE` skips the computation but `aialgo_sizeof_training_memory()` still counts the
  gradients. For "train only the last layer" on a big model, it is cheaper to cache the
  features of the frozen part and train a small separate head model.
* `AILAYER_SETTINGS_NO_INPUT_GRADIENT` on the first trainable layer skips the unneeded input
  gradient and saves one matrix multiplication per sample in the backward pass.
* Buffers should be aligned (`__aligned(8)` is safe on all targets).

## Sample

[`samples/xor_training`](samples/xor_training) trains the XOR network on the device, prints
the loss and predictions, then freezes the first layer and checks that only the second
layer keeps learning.

```bash
# On the host, no hardware needed
west build -b native_sim/native/64 path/to/AIfES_Zephyr_Module/samples/xor_training \
    -- -DZEPHYR_EXTRA_MODULES=path/to/AIfES_Zephyr_Module
./build/zephyr/zephyr.exe

# In QEMU, with CMSIS-DSP
west build -p -b qemu_cortex_m3 path/to/AIfES_Zephyr_Module/samples/xor_training \
    -- -DZEPHYR_EXTRA_MODULES=path/to/AIfES_Zephyr_Module -DCONFIG_AIFES_CMSIS_F32=y
west build -t run
```

If the module is in your west manifest, leave out `-DZEPHYR_EXTRA_MODULES=...`. The sample is
also a Twister test:

```bash
west twister -T path/to/AIfES_Zephyr_Module/samples -p native_sim -p qemu_cortex_m3 \
    -x ZEPHYR_EXTRA_MODULES=path/to/AIfES_Zephyr_Module
```

## API documentation

The API is the same as in AIfES for Arduino, so the upstream resources apply directly:

* [AIfES API reference (Doxygen)](https://fraunhofer-ims.github.io/AIfES_for_Arduino/):
  layers, losses, optimizers, tensor macros, the "AIfES Express" high-level API
* [Upstream examples](https://github.com/Fraunhofer-IMS/AIfES_for_Arduino/tree/main/examples):
  the code in `setup()`/`loop()` ports to Zephyr by replacing `Serial.print` with `printk`
* [`etc/python`](https://github.com/Fraunhofer-IMS/AIfES_for_Arduino/tree/main/etc/python)
  upstream: helpers to export Keras/PyTorch weights for AIfES

The headers in [`src/`](src) are documented as well. Start with `aifes.h`, `aifes_basic.h`
and `core/aifes_core.h`.

## Differences from AIfES for Arduino

Changes in this fork, as required by AGPL-3.0 section 5(a):

* Added the Zephyr integration in `zephyr/` (module.yml, Kconfig, CMake, `printk` backend,
  CMSIS-DSP include shim) and `samples/xor_training`.
* `src/aifes_config.h`: when built under Zephyr (`__ZEPHYR__`), the settings come from
  Kconfig. Builds outside Zephyr behave as before.
* Performance fix in the element-wise math loops (`aimath_*_default.c`, `aimath_q7.c`,
  `aimath_q31.c`): the element count is computed once instead of in every loop iteration.
  Training is about 40 % faster without link-time optimization.
* Removed Arduino-specific and generated files: the Arduino Serial glue
  (`src/aifes_config.cpp`), the Arduino CMSIS copy script (`src/CMSIS`), Arduino examples,
  Arduino library metadata (`library.properties`, `keywords.txt`), IDE installation guides
  and the generated Doxygen HTML (available online, see above).

The AVR (`avr_pgm`) sources are kept but not built, as Zephyr does not support AVR.

## License

AIfES is © Fraunhofer Institute for Microelectronic Circuits and Systems IMS and is
dual licensed:

* **GNU Affero General Public License v3.0** (see [LICENSE](LICENSE)) for open source projects.
  This fork and the Zephyr integration are distributed under the same license.
* **Commercial license** from Fraunhofer IMS if you do not want to publish your firmware's
  source code under AGPL-3.0. Contact Fraunhofer IMS via the
  [AIfES cooperation page](https://www.ims.fraunhofer.de/en/Business-Unit/Industry/Industrial-AI/Artificial-Intelligence-for-Embedded-Systems-AIfES/AIFES_Cooperation.html).

This is an unofficial port and is not affiliated with Fraunhofer IMS.

If you use AIfES in research, please cite it (see [CITATION.cff](CITATION.cff)):

> L. Wulfert et al., "AIfES: A Next-Generation Edge AI Framework," *IEEE Transactions on
> Pattern Analysis and Machine Intelligence*, 2024. doi:10.1109/TPAMI.2024.3355495
