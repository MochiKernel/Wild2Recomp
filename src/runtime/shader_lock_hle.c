/* A missing lock in the kit's renderer.

   The renderer keeps one table with the shader code of every program (vk_shader.cpp: codes). Looking a program up can add it,
   so every user of the table takes mkwvk::shader_mu first, except two: program_code_keys and compute_code_key. With one
   recording thread that is harmless. With RX_VK_PARALLEL several threads record at once: one of them read the table while
   another was adding to it, and the game crashed (2026-12-25, about 28 s after Continue).

   Both functions copy what they need before they return, so holding the lock around the kit's version is enough.
   scripts/runtime_patch.py renames the originals. Neither is called with the lock already held. */

typedef struct Mutex Mutex; /* std::mutex */
extern Mutex shader_mu __asm__("_ZN5mkwvk9shader_muE");
void mutex_lock(Mutex *m) __asm__("_ZNSt3__15mutex4lockEv");
void mutex_unlock(Mutex *m) __asm__("_ZNSt3__15mutex6unlockEv");

/* std::string program_code_keys(const NvnState &): the caller passes the place for the string first. */
void *pero_kit_program_code_keys(void *string, const void *state);
void *program_code_keys(void *string, const void *state) __asm__("_ZN5mkwvk17program_code_keysERKNS_8NvnStateE");
void *program_code_keys(void *string, const void *state) {
    mutex_lock(&shader_mu);
    void *result = pero_kit_program_code_keys(string, state);
    mutex_unlock(&shader_mu);
    return result;
}

unsigned long long pero_kit_compute_code_key(const void *state);
unsigned long long compute_code_key(const void *state) __asm__("_ZN5mkwvk16compute_code_keyERKNS_8NvnStateE");
unsigned long long compute_code_key(const void *state) {
    mutex_lock(&shader_mu);
    const unsigned long long key = pero_kit_compute_code_key(state);
    mutex_unlock(&shader_mu);
    return key;
}
