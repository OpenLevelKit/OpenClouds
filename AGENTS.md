# Working on OpenClouds

OpenClouds is a free MIT plugin for Unreal Engine 5.9. Contributions from people and AI agents are welcome. Preserve licenses and build with original or redistributable assets. Document the sources of physical assumptions. Compare public features without importing third-party plugin content.

- Keep the forecast portable and deterministic. Use kilometres for sky distances, metres per second for wind, millimetres per hour for rain and Unreal centimetres at the scene boundary. Document the clock for each effect. Test boundaries, invalid inputs, large time steps and repeatable seeks.
- Keep integrations out of the runtime dependency list. Pinewater owns the connections between plugins. Keep editor tools out of packaged targets. Separate MCP reads from edits and support Undo for edits.
- Follow README.md to test changes. Compare native volume and portable views at matching times. Include camera, resolution, renderer, warm-up, workload and limitations with any timing claims. Do not infer platform support from a shader compiling.
- Check generated assets, captures and public text. Never commit private paths, credentials, raw logs, source import metadata or build output.
- Update the guide and agent skill. Review OpenLevelKit/Showcase for each change, including internal work. Pin the tested public revision in Dependencies.json, assemble fresh and run its native and browser tests. Keep unpublished pins local.
- Include the plugin and integration in one companion documentation PR for the change on OpenLevelKit/OpenLevelKit targeting main. Follow the separate website checkout's AGENTS.md and README.md and report the PR and tests. Publish, merge and deploy only with authorization.
