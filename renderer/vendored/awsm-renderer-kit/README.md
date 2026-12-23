# awsm-renderer-kit v0.1.9, on awsm-renderer 0.49

The `crates/` of [awsm-renderer-kit](https://github.com/awsm-fun/awsm-renderer-kit)
at tag `v0.1.9`, unmodified. Only `Cargo.toml` differs: it asks for
awsm-renderer 0.49.0 instead of 0.47.0 and the latest serde crates, and leaves
out the example.

`renderer/Cargo.toml` patches the kit's git dependency with this copy. Delete
it, and the `[patch]` table there, once the kit has a tag built for 0.49.
Its unit tests read fixtures that are not copied here, so run them in the kit.
