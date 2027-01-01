/*
 * DNDcoin genesis miner: searches a nonce whose yespower hash meets the target.
 *
 *   yespower_miner --selftest
 *   yespower_miner <76-byte header prefix, hex> <target, 64 hex digits big-endian> [threads]
 *
 * PoW: yespower 1.0, N = 2048, r = 32, pers = "DNDcoin", over the 80-byte header
 * (the prefix followed by the little-endian nonce). The 32-byte result is read as a
 * little-endian 256-bit number, exactly like uint256/arith_uint256 in DNDcoin Core.
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "yespower.h"

static const char PERS[] = "DNDcoin";
static const yespower_params_t DND_PARAMS = {YESPOWER_1_0, 2048, 32, (const uint8_t *)PERS, sizeof(PERS) - 1};

static uint8_t g_prefix[76];
static uint8_t g_target_le[32];
static int g_threads = 1;
static volatile int g_found = 0;
static uint32_t g_nonce;
static uint8_t g_hash[32];
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static int hex_to_bytes(const char *hex, uint8_t *out, size_t len)
{
	if (strlen(hex) != len * 2) return -1;
	for (size_t i = 0; i < len; i++) {
		unsigned int v;
		if (sscanf(hex + 2 * i, "%2x", &v) != 1) return -1;
		out[i] = (uint8_t)v;
	}
	return 0;
}

/* hash <= target, both little-endian 256-bit numbers */
static int meets_target(const uint8_t *h)
{
	for (int i = 31; i >= 0; i--) {
		if (h[i] < g_target_le[i]) return 1;
		if (h[i] > g_target_le[i]) return 0;
	}
	return 1;
}

static void *worker(void *arg)
{
	uint32_t nonce = (uint32_t)(uintptr_t)arg;
	uint8_t header[80];
	yespower_binary_t out;

	memcpy(header, g_prefix, 76);
	for (;;) {
		if (g_found) return NULL;
		header[76] = (uint8_t)nonce;
		header[77] = (uint8_t)(nonce >> 8);
		header[78] = (uint8_t)(nonce >> 16);
		header[79] = (uint8_t)(nonce >> 24);
		if (yespower_tls(header, sizeof(header), &DND_PARAMS, &out)) {
			fprintf(stderr, "yespower failed (out of memory?)\n");
			exit(2);
		}
		if (meets_target(out.uc)) {
			pthread_mutex_lock(&g_lock);
			if (!g_found) {
				g_found = 1;
				g_nonce = nonce;
				memcpy(g_hash, out.uc, 32);
			}
			pthread_mutex_unlock(&g_lock);
			return NULL;
		}
		if (nonce > UINT32_MAX - (uint32_t)g_threads) {
			return NULL; /* this thread's share of the nonce space is exhausted */
		}
		nonce += (uint32_t)g_threads;
	}
}

static int selftest(void)
{
	/* Upstream test vector (TESTS-OK): yespower(10, 2048, 32, NULL) over src[i] = i * 3 */
	static const char expected[] = "d5efb813cd263e9b34540130233cbbc6a921fbff3431e5ec1a1abde2aea6ff4d";
	yespower_params_t params = {YESPOWER_1_0, 2048, 32, NULL, 0};
	uint8_t src[80];
	yespower_binary_t out;
	char got[65];

	for (int i = 0; i < 80; i++) src[i] = (uint8_t)(i * 3);
	if (yespower_tls(src, sizeof(src), &params, &out)) return 1;
	for (int i = 0; i < 32; i++) sprintf(got + 2 * i, "%02x", out.uc[i]);
	printf("upstream vector: %s\n", strcmp(got, expected) == 0 ? "OK" : "MISMATCH");
	if (strcmp(got, expected) != 0) return 1;

	if (yespower_tls(src, sizeof(src), &DND_PARAMS, &out)) return 1;
	for (int i = 0; i < 32; i++) sprintf(got + 2 * i, "%02x", out.uc[i]);
	printf("DNDcoin pers, same input: %s\n", got);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc == 2 && strcmp(argv[1], "--selftest") == 0) return selftest();
	if (argc < 3 || argc > 4) {
		fprintf(stderr, "usage: %s --selftest | <prefix76-hex> <target-hex-be> [threads]\n", argv[0]);
		return 1;
	}
	uint8_t target_be[32];
	if (hex_to_bytes(argv[1], g_prefix, 76) || hex_to_bytes(argv[2], target_be, 32)) {
		fprintf(stderr, "bad hex input\n");
		return 1;
	}
	for (int i = 0; i < 32; i++) g_target_le[i] = target_be[31 - i];
	if (argc == 4) g_threads = atoi(argv[3]);
	if (g_threads < 1 || g_threads > 256) g_threads = 1;

	pthread_t th[256];
	for (int t = 0; t < g_threads; t++) pthread_create(&th[t], NULL, worker, (void *)(uintptr_t)t);
	for (int t = 0; t < g_threads; t++) pthread_join(th[t], NULL);

	if (!g_found) {
		fprintf(stderr, "no nonce found: change nTime and retry\n");
		return 3;
	}
	printf("nonce=%u powhash=", g_nonce);
	for (int i = 31; i >= 0; i--) printf("%02x", g_hash[i]);
	printf("\n");
	return 0;
}
