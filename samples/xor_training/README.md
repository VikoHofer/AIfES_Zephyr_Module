# AIfES XOR training sample

Trains a 2-3-1 neural network on the XOR function directly on the device:

1. Builds the model (dense + sigmoid layers, MSE loss) and asks AIfES for the memory sizes.
2. Trains for 300 epochs with Adam and prints the loss every 100 epochs.
3. Runs inference on the four XOR inputs.
4. Freezes the first dense layer and trains 20 more epochs, then checks that only the
   second layer changed (the basis for transfer learning on the device).

All memory is static, no heap is used. With `CONFIG_AIFES_CMSIS_F32=y` the dense layers use
the CMSIS-DSP implementation.

## Building and running

```bash
west build -b native_sim/native/64 samples/xor_training -- -DZEPHYR_EXTRA_MODULES=<path to this module>
./build/zephyr/zephyr.exe
```

Leave out `-DZEPHYR_EXTRA_MODULES` if the module is in your west manifest. Any board with
about 24 kB flash and 10 kB RAM works.

## Sample output

```
AIfES on Zephyr (native_sim/native/64)
parameter memory: 52 bytes
training memory: 700 bytes
epoch   0  loss 1.005
epoch 100  loss 0.008
epoch 200  loss 0.003
final loss 0.002
in 0 0  target 0  out 0.021
in 0 1  target 1  out 0.988
in 1 0  target 1  out 0.974
in 1 1  target 0  out 0.019
freeze test: dense_1 unchanged, dense_2 changed
XOR training: PASS
```
