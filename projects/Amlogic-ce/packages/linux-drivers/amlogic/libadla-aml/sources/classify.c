// SPDX-License-Identifier: GPL-2.0-only
#include <math.h>
#include <stdio.h>
#include <nn_sdk.h>

int main(int argc, char **argv)
{
  static unsigned char pixels[224 * 224 * 3];
  if (argc != 3)
    return 2;
  FILE *fp = fopen(argv[2], "rb");
  if (!fp || fread(pixels, 1, sizeof pixels, fp) != sizeof pixels ||
      fgetc(fp) != EOF || ferror(fp))
  {
    fprintf(stderr, "Invalid 224x224 RGB input\n");
    if (fp) fclose(fp);
    return 2;
  }
  fclose(fp);
  aml_config cfg = {0};
  cfg.typeSize = sizeof cfg;
  cfg.nbgType = NN_ADLA_FILE;
  cfg.path = argv[1];
  cfg.modelType = ADLA_LOADABLE;
  void *ctx = aml_module_create(&cfg);
  if (!ctx)
  {
    fprintf(stderr, "ADLA model creation failed\n");
    return 3;
  }

  int status = 4;
  nn_input in = {0};
  in.input_type = BINARY_RAW_DATA;
  in.size = sizeof pixels;
  in.input = pixels;
  if (aml_module_input_set(ctx, &in) != 0)
    goto done;
  status = 5;
  aml_output_config_t out = {0};
  out.typeSize = sizeof out;
  out.format = AML_OUTDATA_FLOAT32;
  nn_output *r = aml_module_output_get(ctx, out);
  if (!r || !r->num || !r->out[0].buf)
    goto done;
  size_t bytes = r->out[0].size;
  if (bytes != 1000 * sizeof(float) && bytes != 1001 * sizeof(float))
    goto done;
  const float *scores = (const float *)r->out[0].buf;
  size_t best = 0;
  for (size_t i = 0; i < bytes / sizeof(float); ++i)
  {
    if (!isfinite(scores[i])) goto done;
    if (scores[i] > scores[best]) best = i;
  }
  printf("ADLA fish top1=%zu expected=2 score=%.5f\n", best, (double)scores[best]);
  status = best == 2 ? 0 : 6;
done:
  aml_module_destroy(ctx);
  if (status) fprintf(stderr, "ADLA inference failed at stage %d\n", status);
  return status;
}
