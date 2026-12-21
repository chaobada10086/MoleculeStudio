# Third-party notices — MoleculeStudio

## Offline drug structure data asset

| Component | Distribution and license evidence |
| --- | --- |
| ChEMBL 37 approved small-molecule drug subset (`drug_library/drugs_chembl.tsv`) | Separate data asset derived from [ChEMBL 37](https://www.ebi.ac.uk/chembl/) (EMBL-EBI, release 2026-05-01), licensed under **CC BY-SA 3.0** ([ChEMBL licensing](https://chembl.github.io/chembl-licensing/)). Exact source endpoint, build date, curation steps, SHA-256 digest and ShareAlike attribution ship in [`drug_library/ATTRIBUTION.md`](studio/drug_library/ATTRIBUTION.md) and [`drug_library/LICENSE-CC-BY-SA-3.0.txt`](studio/drug_library/LICENSE-CC-BY-SA-3.0.txt). MoleculeStudio application source code remains under the repository's project license. |

## Renderer and vector tracing in 1.0.8.0

| Component | Distribution and license evidence |
| --- | --- |
| Tachyon 0.99 beta 6 | Static C renderer, BSD-3-Clause, copyright John E. Stone. [Upstream](https://github.com/thesketh/Tachyon), [vendored sources and build notes](studio/third_party/tachyon/README.md), [full license](studio/third_party/tachyon/LICENSE). The desktop build embeds the notice in the executable and copies it to `Tachyon-LICENSE.txt`. |
| VTracer Python 1.0.0 | The [wheel metadata](studio/trace_runtime/vtracer-1.0.0.dist-info/METADATA) declares MIT OR Apache-2.0. The bundle includes the [MIT notice](studio/trace_runtime/LICENSE) and its [CycloneDX dependency inventory](studio/trace_runtime/vtracer-1.0.0.dist-info/sboms/vtracer-py.cyclonedx.json). [Upstream sources](https://github.com/visioncortex/vtracer). |

The local MCP adapter uses the MCP Python SDK 1.x from the client's Python environment. The connect script accepts an existing Python environment or provisions a user-local environment with the SDK. Image processing and geometry reuse the existing OpenCV, NumPy, Pillow and RDKit distributions listed in [Dependencies](DEPENDENCIES.md).

## Physicochemical properties in 1.0.7.0

See the [component inventory and original licenses](studio/property_runtime/NOTICES.html) and [machine-readable supplement](studio/property_runtime/inventory.json) for Indigo, the thermo Joback data, RDKit and the Microsoft runtime DLLs. The installed application includes these files in `property_runtime/`.

## Historical portable distribution (0.95)

Reviewed on 2026-11-01 against the portable distribution.

The earlier 39 license placeholders have been resolved. The inventory includes 27 additional embedded sharp/libvips libraries. All component license texts, original attributions and evidence are in the linked files.

Component count: 712. Remaining license placeholders: 0.

Third-party licenses remain in force. MITNC-1.0 applies only to project material within the scope described in NOTICE. The Microsoft runtime is proprietary and is identified separately.

Corresponding sources, patches and build recipes are supplied in the separate `MoleculeStudio-0.9.4.1-ThirdPartySources.zip` download alongside the portable ZIP, under `third-party-sources/` within that archive. See [SOURCES.txt](SOURCES.txt) and [SOURCE_AVAILABILITY.json](SOURCE_AVAILABILITY.json). No future written offer is used.

The executable permits replacement of compatible third-party DLLs, Python sources, Java runtime and OPSIN JAR. Reverse engineering to debug modifications to LGPL-covered libraries is not restricted by the project.

## MIT, BSD and other permissive components

| Component | Version | License | Full license / attribution |
| --- | --- | --- | --- |
| @anthropic-ai/sdk | 0.129.0 | MIT | [Text and provenance](licenses/npm/anthropic-ai-sdk-0.129.0.txt) |
| @babel/code-frame | 7.29.7 | MIT | [Text and provenance](licenses/npm/babel-code-frame-7.29.7.txt) |
| @babel/helper-validator-identifier | 7.29.7 | MIT | [Text and provenance](licenses/npm/babel-helper-validator-identifier-7.29.7.txt) |
| @babel/runtime | 7.29.10 | MIT | [Text and provenance](licenses/npm/babel-runtime-7.29.10.txt) |
| @deepseek-ai/cordis | 4.0.5 | MIT | [Text and provenance](licenses/npm/deepseek-ai-cordis-4.0.5.txt) |
| @deepseek-ai/cordis-plugin-group | 1.0.5 | MIT | [Text and provenance](licenses/npm/deepseek-ai-cordis-plugin-group-1.0.5.txt) |
| @deepseek-ai/cordis-plugin-include | 1.0.10 | MIT | [Text and provenance](licenses/npm/deepseek-ai-cordis-plugin-include-1.0.10.txt) |
| @deepseek-ai/cordis-plugin-loader | 1.0.6 | MIT | [Text and provenance](licenses/npm/deepseek-ai-cordis-plugin-loader-1.0.6.txt) |
| @deepseek-ai/cordis-plugin-timer | 1.1.7 | MIT | [Text and provenance](licenses/npm/deepseek-ai-cordis-plugin-timer-1.1.7.txt) |
| @deepseek-ai/cosmokit | 1.8.6 | MIT | [Text and provenance](licenses/npm/deepseek-ai-cosmokit-1.8.6.txt) |
| @deepseek-ai/dsh | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-acp | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-acp-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-acp-app | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-acp-app-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-agent | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-agent-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-agent-default-model | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-agent-default-model-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-agent-instructions | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-agent-instructions-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-agent-loop | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-agent-loop-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-agent-preset | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-agent-preset-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-agent-preset-registry | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-agent-preset-registry-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-agent-tool-presentation | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-agent-tool-presentation-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-anonymous-user-id | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-anonymous-user-id-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-api-account-controller | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-api-account-controller-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-api-gateway | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-api-gateway-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-api-job-controller | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-api-job-controller-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-api-remote-access | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-api-remote-access-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-api-remotes | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-api-remotes-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-api-session-controller | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-api-session-controller-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-api-settings-controller | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-api-settings-controller-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-api-terminal-controller | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-api-terminal-controller-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-api-workspace-controller | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-api-workspace-controller-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-api-workspace-files | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-api-workspace-files-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-app-boot | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-app-boot-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-atomic-write | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-atomic-write-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-attachment | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-attachment-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-attachment-local | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-attachment-local-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-authorization | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-authorization-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-base | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-base-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-bash-local | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-bash-local-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-bash-sandbox | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-bash-sandbox-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-brand | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-brand-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-chunked-list | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-chunked-list-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-connection | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-connection-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-file-upload | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-file-upload-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-hmr | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-hmr-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-locale | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-locale-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-modules | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-modules-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-product-analytics | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-product-analytics-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-resources | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-resources-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-shortcuts | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-shortcuts-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-agent-preset | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-agent-preset-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-approval | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-approval-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-attachment | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-attachment-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-brand-official | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-brand-official-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-chat | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-chat-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-commands | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-commands-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-conversation | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-conversation-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-cordis | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-cordis-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-deepseek-model-label-1017 | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-deepseek-model-label-1017-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-deliverables | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-deliverables-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-directory-picker-browse | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-directory-picker-browse-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-directory-picker-native | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-directory-picker-native-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-goal | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-goal-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-input-trigger | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-input-trigger-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-jobs | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-jobs-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-layout | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-layout-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-message-feedback | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-message-feedback-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-model-selection | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-model-selection-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-open-in-app | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-open-in-app-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-permission-presets | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-permission-presets-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-plan | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-plan-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-plugin-manager | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-plugin-manager-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-plugin-market | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-plugin-market-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-reference | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-reference-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-renderer | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-renderer-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-schedule | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-schedule-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-secret-mask | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-secret-mask-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-session | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-session-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings-account | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-account-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings-agent-loop | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-agent-loop-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings-general | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-general-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings-models | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-models-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings-plugin-inventory | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-plugin-inventory-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings-plugins | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-plugins-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings-session-log | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-session-log-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings-shell | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-shell-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings-subagent | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-subagent-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-settings-web-search | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-settings-web-search-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-shortcuts | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-shortcuts-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-sidebar | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-sidebar-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-sidebar-browser | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-sidebar-browser-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-sidebar-documentpreview | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-sidebar-documentpreview-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-sidebar-files | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-sidebar-files-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-sidebar-right | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-sidebar-right-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-sidebar-terminal | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-sidebar-terminal-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-skill | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-skill-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-subagent | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-subagent-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-theme | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-theme-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-tool | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-tool-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-trajectory | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-trajectory-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-user-questions | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-user-questions-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-workflow-run | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-workflow-run-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-client-ui-workspace | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-client-ui-workspace-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-cmdline | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-cmdline-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-command-compact | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-command-compact-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-command-feedback | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-command-feedback-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-command-goal | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-command-goal-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-commands | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-commands-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-compaction | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-compaction-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-compaction-basic | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-compaction-basic-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-compaction-image-offload | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-compaction-image-offload-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-compaction-tool-result-pruner | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-compaction-tool-result-pruner-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-config-editor | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-config-editor-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-cordis-client-runner | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-cordis-client-runner-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-cordis-host-runner | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-cordis-host-runner-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-credentials | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-credentials-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-credentials-local | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-credentials-local-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-deepseek-account | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-deepseek-account-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-deepseek-account-platform | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-deepseek-account-platform-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-deepseek-llm-api-extensions | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-deepseek-llm-api-extensions-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-deque | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-deque-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-desktop-host | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-desktop-host-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-agent-team | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-agent-team-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-agent-team-profile | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-agent-team-profile-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-api-speech-to-text | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-api-speech-to-text-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-auto-review | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-auto-review-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-badge-skill-bundle | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-badge-skill-bundle-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-client-ui-agent-team | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-client-ui-agent-team-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-client-ui-cot-translation | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-client-ui-cot-translation-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-client-ui-voice-input | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-client-ui-voice-input-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-cot-translation-bundle | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-cot-translation-bundle-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-inspector | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-inspector-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-inspector-profile | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-inspector-profile-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-plugin-market-bundle | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-plugin-market-bundle-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-ralph-bundle | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-ralph-bundle-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-session-inspector | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-session-inspector-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-session-search | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-session-search-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-session-titles-bundle | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-session-titles-bundle-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-speech-to-text | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-speech-to-text-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-speech-to-text-sensevoice | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-speech-to-text-sensevoice-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-terminal-bundle | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-terminal-bundle-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-tool-agent-team | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-tool-agent-team-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-tool-worktree | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-tool-worktree-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-translator | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-translator-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-voice-input-bundle | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-voice-input-bundle-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-experimental-worktree | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-experimental-worktree-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-file-reference | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-file-reference-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-file-reference-local | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-file-reference-local-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-fs | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-fs-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-fs-local | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-fs-local-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-fs-observation-policy | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-fs-observation-policy-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-fs-sandbox | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-fs-sandbox-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-goal | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-goal-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-goal-round-driver | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-goal-round-driver-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-harness-dev-context | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-harness-dev-context-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-headless | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-headless-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-hmr | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-hmr-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-home-paths | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-home-paths-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-host-directory-picker | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-host-directory-picker-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-host-directory-picker-auto | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-host-directory-picker-auto-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-host-directory-picker-browse | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-host-directory-picker-browse-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-host-directory-picker-native | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-host-directory-picker-native-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-host-frontend-static | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-host-frontend-static-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-host-open-in-app | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-host-open-in-app-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-host-plugin-inventory | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-host-plugin-inventory-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-host-product-telemetry-otel | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-host-product-telemetry-otel-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-host-webserver | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-host-webserver-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-http-proxy | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-http-proxy-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-jobs | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-jobs-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-jobs-local | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-jobs-local-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-launch-environment | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-launch-environment-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-lazy-require | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-lazy-require-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-llm | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-llm-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-llm-deepseek | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-llm-deepseek-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-llm-deepseek-account | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-llm-deepseek-account-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-llm-deepseek-api-key | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-llm-deepseek-api-key-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-llm-pi-ai | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-llm-pi-ai-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-llm-retry | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-llm-retry-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-mcp-client | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-mcp-client-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-mcp-resources | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-mcp-resources-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-message-feedback | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-message-feedback-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-native-command | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-native-command-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-office-to-pdf | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-office-to-pdf-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-otel | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-otel-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-output-retention | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-output-retention-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-package-manifest | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-package-manifest-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-permission-presets | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-permission-presets-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-persona | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-persona-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-plan-mode | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-plan-mode-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-plugin-manager | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-plugin-manager-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-plugin-market | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-plugin-market-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-plugin-market-index | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-plugin-market-index-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-plugin-package-inventory-deepseek | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-plugin-package-inventory-deepseek-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-ptc-runtime | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-ptc-runtime-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-ptc-runtime-node | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-ptc-runtime-node-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-pwsh-local | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-pwsh-local-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-pwsh-sandbox | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-pwsh-sandbox-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-repeat-tool-reminder | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-repeat-tool-reminder-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-sandbox | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-sandbox-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-sandbox-local | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-sandbox-local-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-sandbox-policy | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-sandbox-policy-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-sandbox-windows-acl | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-sandbox-windows-acl-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-schedule | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-schedule-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-scope | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-scope-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-sdk-app | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-sdk-app-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-sdk-jsonrpc-server | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-sdk-jsonrpc-server-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-sdk-minimal | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-sdk-minimal-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-sdk-protocol | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-sdk-protocol-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-checkpoint-policy | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-checkpoint-policy-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-format | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-format-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-format-catalog | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-format-catalog-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-format-v0-to-v1 | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-format-v0-to-v1-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-format-v1-to-v2 | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-format-v1-to-v2-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-format-v2-to-v3 | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-format-v2-to-v3-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-format-v3-to-v4 | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-format-v3-to-v4-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-log-deepseek | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-log-deepseek-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-log-export | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-log-export-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-persistence | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-persistence-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-persistence-jsonl | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-persistence-jsonl-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-projection | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-projection-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-projection-cache | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-projection-cache-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-query | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-query-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-query-sqlite | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-query-sqlite-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-reference | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-reference-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-stats | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-stats-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-telemetry | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-telemetry-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-telemetry-otel | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-telemetry-otel-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-title | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-title-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-title-all-prompts-llm | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-title-all-prompts-llm-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-title-first-prompt-llm | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-title-first-prompt-llm-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-title-llm | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-title-llm-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-session-turn-outline | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-session-turn-outline-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-settings | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-settings-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-shell | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-shell-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-shell-env | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-shell-env-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-skill | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-skill-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-skill-badge | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-skill-badge-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-skill-filesystem | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-skill-filesystem-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-skill-office | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-skill-office-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-spill | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-spill-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-spill-local | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-spill-local-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-spill-policy | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-spill-policy-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-storage | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-storage-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-storage-domain | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-storage-domain-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-storage-json | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-storage-json-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-subagent | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-subagent-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-subagent-fork-in-process | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-subagent-fork-in-process-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-subagent-spawn-in-process | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-subagent-spawn-in-process-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-subprocess | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-subprocess-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-subprocess-local | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-subprocess-local-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-system-prompt | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-system-prompt-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-terminal | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-terminal-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-terminal-bash | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-terminal-bash-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-time-context | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-time-context-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-timeout | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-timeout-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tmux-context | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tmux-context-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-token-meter | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-token-meter-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-ask-user | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-ask-user-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-bash | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-bash-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-bash-persistent | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-bash-persistent-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-call-timeout-policy | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-call-timeout-policy-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-cordis | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-cordis-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-fs | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-fs-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-fs-search | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-fs-search-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-goal | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-goal-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-jobs | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-jobs-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-present | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-present-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-pwsh | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-pwsh-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-pwsh-persistent | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-pwsh-persistent-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-ralph | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-ralph-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-schedule | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-schedule-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-session-query | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-session-query-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-skill | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-skill-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-str-replace-editor | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-str-replace-editor-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-subagent | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-subagent-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-subagent-control | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-subagent-control-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-terminal | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-terminal-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-todo | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-todo-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-web | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-web-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-workflow | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-workflow-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-working-directory | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-working-directory-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tool-workspace-dependencies | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tool-workspace-dependencies-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-tools | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-tools-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-typert-loader | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-typert-loader-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-typert-protocol | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-typert-protocol-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-typert-registry | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-typert-registry-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-user-approval | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-user-approval-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-user-questions | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-user-questions-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-util-code-language | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-util-code-language-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-util-crypto | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-util-crypto-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-util-time | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-util-time-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-util-values | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-util-values-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-util-workspace-path | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-util-workspace-path-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-web | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-web-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-web-app | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-web-app-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-web-deepseek-api | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-web-deepseek-api-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-web-fetch-http | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-web-fetch-http-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-web-frontend | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-web-frontend-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-web-search-deepseek | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-web-search-deepseek-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-win32-process | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-win32-process-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-workflow | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-workflow-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-workflow-ptc | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-workflow-ptc-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-working-directory | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-working-directory-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-workspace | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-workspace-0.2.1-rc.2.txt) |
| @deepseek-ai/dsh-workspace-changes | 0.2.1-rc.2 | MIT | [Text and provenance](licenses/npm/deepseek-ai-dsh-workspace-changes-0.2.1-rc.2.txt) |
| @deepseek-ai/node-addon-system | 0.1.2 | BSD-3-Clause | [Text and provenance](licenses/npm/deepseek-ai-node-addon-system-0.1.2.txt) |
| @deepseek-ai/schemastery | 3.18.5 | MIT | [Text and provenance](licenses/npm/deepseek-ai-schemastery-3.18.5.txt) |
| @earendil-works/pi-ai | 1.1.0 | MIT | [Text and provenance](licenses/npm/earendil-works-pi-ai-1.1.0.txt) |
| @earendil-works/pi-telemetry | 1.3.0 | MIT | [Text and provenance](licenses/npm/earendil-works-pi-telemetry-1.3.0.txt) |
| @eslint-community/regexpp | 4.12.2 | MIT | [Text and provenance](licenses/npm/eslint-community-regexpp-4.12.2.txt) |
| @img/colour | 1.1.0 | MIT | [Text and provenance](licenses/npm/img-colour-1.1.0.txt) |
| @joplin/turndown-plugin-gfm | 1.0.68 | MIT | [Text and provenance](licenses/npm/joplin-turndown-plugin-gfm-1.0.68.txt) |
| @js-temporal/polyfill | 0.5.1 | ISC | [Text and provenance](licenses/npm/js-temporal-polyfill-0.5.1.txt) |
| @keyv/serialize | 1.1.1 | MIT | [Text and provenance](licenses/npm/keyv-serialize-1.1.1.txt) |
| @koromix/koffi-win32-x64 | 3.1.1 | MIT | [Text and provenance](licenses/npm/koromix-koffi-win32-x64-3.1.1.txt) |
| @mixmark-io/domino | 2.2.0 | BSD-2-Clause | [Text and provenance](licenses/npm/mixmark-io-domino-2.2.0.txt) |
| @modelcontextprotocol/client | 2.2.0 | MIT | [Text and provenance](licenses/npm/modelcontextprotocol-client-2.2.0.txt) |
| @modelcontextprotocol/core | 2.2.0 | MIT | [Text and provenance](licenses/npm/modelcontextprotocol-core-2.2.0.txt) |
| @protobufjs/aspromise | 1.1.2 | BSD-3-Clause | [Text and provenance](licenses/npm/protobufjs-aspromise-1.1.2.txt) |
| @protobufjs/base64 | 1.1.2 | BSD-3-Clause | [Text and provenance](licenses/npm/protobufjs-base64-1.1.2.txt) |
| @protobufjs/codegen | 2.0.5 | BSD-3-Clause | [Text and provenance](licenses/npm/protobufjs-codegen-2.0.5.txt) |
| @protobufjs/eventemitter | 1.1.1 | BSD-3-Clause | [Text and provenance](licenses/npm/protobufjs-eventemitter-1.1.1.txt) |
| @protobufjs/fetch | 1.1.1 | BSD-3-Clause | [Text and provenance](licenses/npm/protobufjs-fetch-1.1.1.txt) |
| @protobufjs/float | 1.0.2 | BSD-3-Clause | [Text and provenance](licenses/npm/protobufjs-float-1.0.2.txt) |
| @protobufjs/path | 1.1.2 | BSD-3-Clause | [Text and provenance](licenses/npm/protobufjs-path-1.1.2.txt) |
| @protobufjs/pool | 1.1.0 | BSD-3-Clause | [Text and provenance](licenses/npm/protobufjs-pool-1.1.0.txt) |
| @protobufjs/utf8 | 1.1.2 | BSD-3-Clause | [Text and provenance](licenses/npm/protobufjs-utf8-1.1.2.txt) |
| @sec-ant/readable-stream | 0.4.1 | MIT | [Text and provenance](licenses/npm/sec-ant-readable-stream-0.4.1.txt) |
| @sindresorhus/is | 7.2.0 | MIT | [Text and provenance](licenses/npm/sindresorhus-is-7.2.0.txt) |
| @sindresorhus/merge-streams | 4.0.0 | MIT | [Text and provenance](licenses/npm/sindresorhus-merge-streams-4.0.0.txt) |
| @stablelib/base64 | 1.0.1 | MIT | [Text and provenance](licenses/npm/stablelib-base64-1.0.1.txt) |
| @standard-schema/spec | 1.1.0 | MIT | [Text and provenance](licenses/npm/standard-schema-spec-1.1.0.txt) |
| @types/http-cache-semantics | 4.2.0 | MIT | [Text and provenance](licenses/npm/types-http-cache-semantics-4.2.0.txt) |
| @types/node | 26.6.5 | MIT | [Text and provenance](licenses/npm/types-node-26.6.5.txt) |
| @types/retry | 0.12.0 | MIT | [Text and provenance](licenses/npm/types-retry-0.12.0.txt) |
| @vscode/ripgrep | 1.18.0 | MIT | [Text and provenance](licenses/npm/vscode-ripgrep-1.18.0.txt) |
| @vscode/ripgrep-win32-x64 | 1.18.0 | MIT | [Text and provenance](licenses/npm/vscode-ripgrep-win32-x64-1.18.0.txt) |
| @xterm/addon-serialize | 0.14.0 | MIT | [Text and provenance](licenses/npm/xterm-addon-serialize-0.14.0.txt) |
| @xterm/headless | 6.0.0 | MIT | [Text and provenance](licenses/npm/xterm-headless-6.0.0.txt) |
| agent-base | 7.1.4 | MIT | [Text and provenance](licenses/npm/agent-base-7.1.4.txt) |
| agent-base | 9.0.0 | MIT | [Text and provenance](licenses/npm/agent-base-9.0.0.txt) |
| ajv | 8.20.0 | MIT | [Text and provenance](licenses/npm/ajv-8.20.0.txt) |
| aom | 3.15.1 | BSD-2-Clause AND LicenseRef-AOM-Patent | [Text and provenance](licenses/native/sharp-aom-3.15.1.txt) |
| argparse | 2.0.1 | Python-2.0 | [Text and provenance](licenses/npm/argparse-2.0.1.txt) |
| automaton | 1.12-4 | BSD-3-Clause | [Text and provenance](licenses/jar/automaton-1.12-4.txt) |
| base64-js | 1.5.1 | MIT | [Text and provenance](licenses/npm/base64-js-1.5.1.txt) |
| bignumber.js | 9.3.1 | MIT | [Text and provenance](licenses/npm/bignumber.js-9.3.1.txt) |
| bowser | 2.14.1 | MIT | [Text and provenance](licenses/npm/bowser-2.14.1.txt) |
| brotli | 1.3.3 | MIT | [Text and provenance](licenses/npm/brotli-1.3.3.txt) |
| buffer-equal-constant-time | 1.0.1 | BSD-3-Clause | [Text and provenance](licenses/npm/buffer-equal-constant-time-1.0.1.txt) |
| bundle-name | 4.1.1 | MIT | [Text and provenance](licenses/npm/bundle-name-4.1.1.txt) |
| byte-counter | 0.1.0 | MIT | [Text and provenance](licenses/npm/byte-counter-0.1.0.txt) |
| bytes | 3.1.2 | MIT | [Text and provenance](licenses/npm/bytes-3.1.2.txt) |
| cacheable-lookup | 7.0.0 | MIT | [Text and provenance](licenses/npm/cacheable-lookup-7.0.0.txt) |
| cacheable-request | 13.0.19 | MIT | [Text and provenance](licenses/npm/cacheable-request-13.0.19.txt) |
| cgif | 0.5.4 | MIT | [Text and provenance](licenses/native/sharp-cgif-0.5.4.txt) |
| chokidar | 5.0.0 | MIT | [Text and provenance](licenses/npm/chokidar-5.0.0.txt) |
| clone | 2.1.2 | MIT | [Text and provenance](licenses/npm/clone-2.1.2.txt) |
| cloudpickle | 3.1.2 | BSD-3-Clause | [Text and provenance](licenses/python/cloudpickle-3.1.2.txt) |
| colorama | 0.4.6 | BSD-3-Clause | [Text and provenance](licenses/python/colorama-0.4.6.txt) |
| commander | 15.0.0 | MIT | [Text and provenance](licenses/npm/commander-15.0.0.txt) |
| compressible | 2.0.18 | MIT | [Text and provenance](licenses/npm/compressible-2.0.18.txt) |
| compression | 1.8.2 | MIT | [Text and provenance](licenses/npm/compression-1.8.2.txt) |
| content-type | 2.1.0 | MIT | [Text and provenance](licenses/npm/content-type-2.1.0.txt) |
| CPython | 3.12.14 | PSF-2.0 | [Text and provenance](licenses/native/cpython.txt) |
| cross-spawn | 7.0.6 | MIT | [Text and provenance](licenses/npm/cross-spawn-7.0.6.txt) |
| data-uri-to-buffer | 4.0.1 | MIT | [Text and provenance](licenses/npm/data-uri-to-buffer-4.0.1.txt) |
| debug | 2.6.9 | MIT | [Text and provenance](licenses/npm/debug-2.6.9.txt) |
| debug | 4.4.3 | MIT | [Text and provenance](licenses/npm/debug-4.4.3.txt) |
| decompress-response | 10.0.0 | MIT | [Text and provenance](licenses/npm/decompress-response-10.0.0.txt) |
| default-browser | 5.5.1 | MIT | [Text and provenance](licenses/npm/default-browser-5.5.1.txt) |
| default-browser-id | 5.0.1 | MIT | [Text and provenance](licenses/npm/default-browser-id-5.0.1.txt) |
| define-lazy-prop | 3.0.0 | MIT | [Text and provenance](licenses/npm/define-lazy-prop-3.0.0.txt) |
| depd | 2.0.0 | MIT | [Text and provenance](licenses/npm/depd-2.0.0.txt) |
| destroy | 1.2.0 | MIT | [Text and provenance](licenses/npm/destroy-1.2.0.txt) |
| dfa | 1.2.0 | MIT | [Text and provenance](licenses/npm/dfa-1.2.0.txt) |
| diff | 9.0.0 | BSD-3-Clause | [Text and provenance](licenses/npm/diff-9.0.0.txt) |
| ee-first | 1.1.1 | MIT | [Text and provenance](licenses/npm/ee-first-1.1.1.txt) |
| encodeurl | 2.0.0 | MIT | [Text and provenance](licenses/npm/encodeurl-2.0.0.txt) |
| escape-html | 1.0.3 | MIT | [Text and provenance](licenses/npm/escape-html-1.0.3.txt) |
| etag | 1.8.1 | MIT | [Text and provenance](licenses/npm/etag-1.8.1.txt) |
| eventsource | 3.0.7 | MIT | [Text and provenance](licenses/npm/eventsource-3.0.7.txt) |
| eventsource-parser | 3.1.1 | MIT | [Text and provenance](licenses/npm/eventsource-parser-3.1.1.txt) |
| execa | 10.1.1 | MIT | [Text and provenance](licenses/npm/execa-10.1.1.txt) |
| Expat (sharp) | 2.8.5 | MIT | [Text and provenance](licenses/native/sharp-expat-sharp-2.8.5.txt) |
| extend | 3.0.2 | MIT | [Text and provenance](licenses/npm/extend-3.0.2.txt) |
| fast-deep-equal | 3.1.3 | MIT | [Text and provenance](licenses/npm/fast-deep-equal-3.1.3.txt) |
| fast-sha256 | 1.3.0 | Unlicense | [Text and provenance](licenses/npm/fast-sha256-1.3.0.txt) |
| fast-uri | 3.1.8 | BSD-3-Clause | [Text and provenance](licenses/npm/fast-uri-3.1.8.txt) |
| fast-uri private benchmark sources | 1.0.0 | BSD-3-Clause | [Text and provenance](licenses/npm/benchmark-1.0.0.txt) |
| fetch-blob | 3.2.0 | MIT | [Text and provenance](licenses/npm/fetch-blob-3.2.0.txt) |
| fflate | 0.8.2 | MIT | [Text and provenance](licenses/npm/fflate-0.8.2.txt) |
| fflate | 0.8.3 | MIT | [Text and provenance](licenses/npm/fflate-0.8.3.txt) |
| figures | 6.1.0 | MIT | [Text and provenance](licenses/npm/figures-6.1.0.txt) |
| filelock | 4.2.4 | MIT | [Text and provenance](licenses/python/filelock-4.2.4.txt) |
| fontconfig | 2.18.3 | LicenseRef-fontconfig | [Text and provenance](licenses/native/sharp-fontconfig-2.18.3.txt) |
| fontkit | 2.0.4 | MIT | [Text and provenance](licenses/npm/fontkit-2.0.4.txt) |
| form-data-encoder | 4.1.0 | MIT | [Text and provenance](licenses/npm/form-data-encoder-4.1.0.txt) |
| formdata-polyfill | 4.0.10 | MIT | [Text and provenance](licenses/npm/formdata-polyfill-4.0.10.txt) |
| FreeType | 2.14.3 | FTL | [Text and provenance](licenses/native/sharp-freetype-2.14.3.txt) |
| fresh | 2.0.0 | MIT | [Text and provenance](licenses/npm/fresh-2.0.0.txt) |
| fsspec | 2026.9.0 | BSD-3-Clause | [Text and provenance](licenses/python/fsspec-2026.9.0.txt) |
| get-stream | 9.0.1 | MIT | [Text and provenance](licenses/npm/get-stream-9.0.1.txt) |
| got | 14.6.6 | MIT | [Text and provenance](licenses/npm/got-14.6.6.txt) |
| HarfBuzz | 14.5.0 | MIT | [Text and provenance](licenses/native/sharp-harfbuzz-14.5.0.txt) |
| Highway | 1.4.0 | BSD-3-Clause | [Text and provenance](licenses/native/sharp-highway-1.4.0.txt) |
| http-cache-semantics | 4.3.0 | BSD-2-Clause | [Text and provenance](licenses/npm/http-cache-semantics-4.3.0.txt) |
| http-errors | 2.0.1 | MIT | [Text and provenance](licenses/npm/http-errors-2.0.1.txt) |
| http-proxy-agent | 9.1.0 | MIT | [Text and provenance](licenses/npm/http-proxy-agent-9.1.0.txt) |
| http2-wrapper | 2.2.1 | MIT | [Text and provenance](licenses/npm/http2-wrapper-2.2.1.txt) |
| https-proxy-agent | 7.0.6 | MIT | [Text and provenance](licenses/npm/https-proxy-agent-7.0.6.txt) |
| https-proxy-agent | 9.1.0 | MIT | [Text and provenance](licenses/npm/https-proxy-agent-9.1.0.txt) |
| inherits | 2.0.4 | ISC | [Text and provenance](licenses/npm/inherits-2.0.4.txt) |
| ipaddr.js | 2.5.0 | MIT | [Text and provenance](licenses/npm/ipaddr.js-2.5.0.txt) |
| is-docker | 3.0.0 | MIT | [Text and provenance](licenses/npm/is-docker-3.0.0.txt) |
| is-in-ssh | 1.0.0 | MIT | [Text and provenance](licenses/npm/is-in-ssh-1.0.0.txt) |
| is-inside-container | 1.0.0 | MIT | [Text and provenance](licenses/npm/is-inside-container-1.0.0.txt) |
| is-plain-obj | 4.1.0 | MIT | [Text and provenance](licenses/npm/is-plain-obj-4.1.0.txt) |
| is-stream | 4.0.1 | MIT | [Text and provenance](licenses/npm/is-stream-4.0.1.txt) |
| is-unicode-supported | 2.1.0 | MIT | [Text and provenance](licenses/npm/is-unicode-supported-2.1.0.txt) |
| is-wsl | 3.1.1 | MIT | [Text and provenance](licenses/npm/is-wsl-3.1.1.txt) |
| isexe | 2.0.0 | ISC | [Text and provenance](licenses/npm/isexe-2.0.0.txt) |
| isorelax | 20090621 | MIT | [Text and provenance](licenses/jar/isorelax-20090621.txt) |
| Jinja2 | 3.1.6 | BSD-3-Clause | [Text and provenance](licenses/python/jinja2-3.1.6.txt) |
| joblib | 1.6.0 | BSD-3-Clause | [Text and provenance](licenses/python/joblib-1.6.0.txt) |
| jose | 6.2.12 | MIT | [Text and provenance](licenses/npm/jose-6.2.12.txt) |
| js-tokens | 4.0.0 | MIT | [Text and provenance](licenses/npm/js-tokens-4.0.0.txt) |
| js-yaml | 4.3.2 | MIT | [Text and provenance](licenses/npm/js-yaml-4.3.2.txt) |
| json-bigint | 1.0.0 | MIT | [Text and provenance](licenses/npm/json-bigint-1.0.0.txt) |
| json-schema-to-ts | 3.1.1 | MIT | [Text and provenance](licenses/npm/json-schema-to-ts-3.1.1.txt) |
| json-schema-traverse | 1.0.0 | MIT | [Text and provenance](licenses/npm/json-schema-traverse-1.0.0.txt) |
| jwa | 2.0.1 | MIT | [Text and provenance](licenses/npm/jwa-2.0.1.txt) |
| jws | 4.0.1 | MIT | [Text and provenance](licenses/npm/jws-4.0.1.txt) |
| keyv | 5.6.0 | MIT | [Text and provenance](licenses/npm/keyv-5.6.0.txt) |
| koffi | 3.1.1 | MIT | [Text and provenance](licenses/npm/koffi-3.1.1.txt) |
| libarchive | 3.8.9 | BSD-2-Clause | [Text and provenance](licenses/native/sharp-libarchive-3.8.9.txt) |
| libffi (sharp) | 3.8.0 | MIT | [Text and provenance](licenses/native/sharp-libffi-sharp-3.8.0.txt) |
| libimagequant (BSD fork) | 2.4.1 | BSD-2-Clause | [Text and provenance](licenses/native/sharp-libimagequant-bsd-fork-2.4.1.txt) |
| libpng | 1.6.58 | Libpng-2.0 | [Text and provenance](licenses/native/sharp-libpng-1.6.58.txt) |
| libtiff | 4.7.2 | libtiff | [Text and provenance](licenses/native/sharp-libtiff-4.7.2.txt) |
| libultrahdr | 2.0.2 | MIT | [Text and provenance](licenses/native/sharp-libultrahdr-2.0.2.txt) |
| libwebp | 1.6.0 | BSD-3-Clause | [Text and provenance](licenses/native/sharp-libwebp-1.6.0.txt) |
| libxml2 | 2.15.4 | MIT | [Text and provenance](licenses/native/sharp-libxml2-2.15.4.txt) |
| Little CMS | 2.19.1 | MIT | [Text and provenance](licenses/native/sharp-little-cms-2.19.1.txt) |
| lowercase-keys | 3.0.0 | MIT | [Text and provenance](licenses/npm/lowercase-keys-3.0.0.txt) |
| MarkupSafe | 3.0.4 | BSD-3-Clause | [Text and provenance](licenses/python/markupsafe-3.0.4.txt) |
| mime-db | 1.54.0 | MIT | [Text and provenance](licenses/npm/mime-db-1.54.0.txt) |
| mime-types | 3.0.2 | MIT | [Text and provenance](licenses/npm/mime-types-3.0.2.txt) |
| mimic-response | 4.0.0 | MIT | [Text and provenance](licenses/npm/mimic-response-4.0.0.txt) |
| minisearch | 7.2.0 | MIT | [Text and provenance](licenses/npm/minisearch-7.2.0.txt) |
| mozjpeg | 0826579 | IJG AND BSD-3-Clause AND Zlib | [Text and provenance](licenses/native/sharp-mozjpeg-0826579.txt) |
| ms | 2.0.0 | MIT | [Text and provenance](licenses/npm/ms-2.0.0.txt) |
| ms | 2.1.3 | MIT | [Text and provenance](licenses/npm/ms-2.1.3.txt) |
| negotiator | 0.6.4 | MIT | [Text and provenance](licenses/npm/negotiator-0.6.4.txt) |
| negotiator | 1.1.0 | MIT | [Text and provenance](licenses/npm/negotiator-1.1.0.txt) |
| networkx | 3.7 | BSD-3-Clause | [Text and provenance](licenses/python/networkx-3.7.txt) |
| nispo | 0.1.7 | BSD-3-Clause | [Text and provenance](licenses/python/nispo-0.1.7.txt) |
| node-addon-api | 7.1.1 | MIT | [Text and provenance](licenses/npm/node-addon-api-7.1.1.txt) |
| node-addon-native-custom-loader | 0.1.9 | MIT | [Text and provenance](licenses/npm/node-addon-native-custom-loader-0.1.9.txt) |
| node-addon-require-builtin | 0.1.9 | MIT | [Text and provenance](licenses/npm/node-addon-require-builtin-0.1.9.txt) |
| node-addon-require-builtin-win32-x64-msvc | 0.1.9 | MIT | [Text and provenance](licenses/npm/node-addon-require-builtin-win32-x64-msvc-0.1.9.txt) |
| node-domexception | 1.0.0 | MIT | [Text and provenance](licenses/npm/node-domexception-1.0.0.txt) |
| node-fetch | 3.3.2 | MIT | [Text and provenance](licenses/npm/node-fetch-3.3.2.txt) |
| node-pty | 1.2.0-beta.15 | MIT | [Text and provenance](licenses/npm/node-pty-1.2.0-beta.15.txt) |
| normalize-url | 8.1.1 | MIT | [Text and provenance](licenses/npm/normalize-url-8.1.1.txt) |
| npm-run-path | 6.0.0 | MIT | [Text and provenance](licenses/npm/npm-run-path-6.0.0.txt) |
| numpy | 2.3.5 | BSD-3-Clause AND 0BSD AND MIT AND Zlib AND CC0-1.0 | [Text and provenance](licenses/python/numpy-2.3.5.txt) |
| numpy | 2.5.4 | BSD-3-Clause AND 0BSD AND MIT AND Zlib AND CC0-1.0 | [Text and provenance](licenses/python/numpy-2.5.4.txt) |
| on-finished | 2.4.1 | MIT | [Text and provenance](licenses/npm/on-finished-2.4.1.txt) |
| on-headers | 1.1.0 | MIT | [Text and provenance](licenses/npm/on-headers-1.1.0.txt) |
| onnxruntime | 1.31.0 | MIT | [Text and provenance](licenses/python/onnxruntime-1.31.0.txt) |
| open | 11.0.4 | MIT | [Text and provenance](licenses/npm/open-11.0.4.txt) |
| opsin-cli | 2.9.0 | MIT | [Text and provenance](licenses/jar/opsin-cli-2.9.0.txt) |
| opsin-core | 2.9.0 | MIT | [Text and provenance](licenses/jar/opsin-core-2.9.0.txt) |
| opsin-inchi | 2.9.0 | MIT | [Text and provenance](licenses/jar/opsin-inchi-2.9.0.txt) |
| p-cancelable | 4.0.1 | MIT | [Text and provenance](licenses/npm/p-cancelable-4.0.1.txt) |
| p-limit | 7.3.3 | MIT | [Text and provenance](licenses/npm/p-limit-7.3.3.txt) |
| p-retry | 4.6.2 | MIT | [Text and provenance](licenses/npm/p-retry-4.6.2.txt) |
| pako | 0.2.9 | MIT | [Text and provenance](licenses/npm/pako-0.2.9.txt) |
| pandas | 3.0.1 | BSD-3-Clause | [Text and provenance](licenses/python/pandas-3.0.1.txt) |
| parse-ms | 4.0.0 | MIT | [Text and provenance](licenses/npm/parse-ms-4.0.0.txt) |
| parseurl | 1.3.3 | MIT | [Text and provenance](licenses/npm/parseurl-1.3.3.txt) |
| partial-json | 0.1.7 | MIT | [Text and provenance](licenses/npm/partial-json-0.1.7.txt) |
| path-key | 3.1.1 | MIT | [Text and provenance](licenses/npm/path-key-3.1.1.txt) |
| path-key | 4.0.0 | MIT | [Text and provenance](licenses/npm/path-key-4.0.0.txt) |
| picocolors | 1.1.1 | ISC | [Text and provenance](licenses/npm/picocolors-1.1.1.txt) |
| picomatch | 4.0.7 | MIT | [Text and provenance](licenses/npm/picomatch-4.0.7.txt) |
| pillow | 12.3.0 | MIT-CMU | [Text and provenance](licenses/python/pillow-12.3.0.txt) |
| pillow | 13.0.0 | MIT-CMU | [Text and provenance](licenses/python/pillow-13.0.0.txt) |
| pixman | 0.46.4 | MIT | [Text and provenance](licenses/native/sharp-pixman-0.46.4.txt) |
| pkce-challenge | 5.0.1 | MIT | [Text and provenance](licenses/npm/pkce-challenge-5.0.1.txt) |
| powershell-utils | 0.2.1 | MIT | [Text and provenance](licenses/npm/powershell-utils-0.2.1.txt) |
| pretty-ms | 9.3.1 | MIT | [Text and provenance](licenses/npm/pretty-ms-9.3.1.txt) |
| protobuf | 7.36.2 | BSD-3-Clause | [Text and provenance](licenses/python/protobuf-7.36.2.txt) |
| protobufjs | 7.6.6 | BSD-3-Clause | [Text and provenance](licenses/npm/protobufjs-7.6.6.txt) |
| proxy-agent-negotiate | 1.1.0 | MIT | [Text and provenance](licenses/npm/proxy-agent-negotiate-1.1.0.txt) |
| pyclipper | 1.4.0 | MIT | [Text and provenance](licenses/python/pyclipper-1.4.0.txt) |
| pypdf | 6.21.2 | BSD-3-Clause | [Text and provenance](licenses/python/pypdf-6.21.2.txt) |
| pypdfium2 | 5.14.0 | BSD-3-Clause | [Text and provenance](licenses/python/pypdfium2-5.14.0.txt) |
| PyYAML | 6.0.3 | MIT | [Text and provenance](licenses/python/pyyaml-6.0.3.txt) |
| quick-lru | 5.1.1 | MIT | [Text and provenance](licenses/npm/quick-lru-5.1.1.txt) |
| range-parser | 1.3.0 | MIT | [Text and provenance](licenses/npm/range-parser-1.3.0.txt) |
| rdkit | 2024.9.6 | BSD-3-Clause | [Text and provenance](licenses/python/rdkit-2024.9.6.txt) |
| readdirp | 5.1.1 | MIT | [Text and provenance](licenses/npm/readdirp-5.1.1.txt) |
| require-from-string | 2.0.2 | MIT | [Text and provenance](licenses/npm/require-from-string-2.0.2.txt) |
| resolve-alpn | 1.2.1 | MIT | [Text and provenance](licenses/npm/resolve-alpn-1.2.1.txt) |
| resolve.exports | 2.0.4 | MIT | [Text and provenance](licenses/npm/resolve.exports-2.0.4.txt) |
| responselike | 4.0.2 | MIT | [Text and provenance](licenses/npm/responselike-4.0.2.txt) |
| restructure | 3.0.2 | MIT | [Text and provenance](licenses/npm/restructure-3.0.2.txt) |
| retry | 0.13.1 | MIT | [Text and provenance](licenses/npm/retry-0.13.1.txt) |
| run-applescript | 7.1.0 | MIT | [Text and provenance](licenses/npm/run-applescript-7.1.0.txt) |
| safe-buffer | 5.2.1 | MIT | [Text and provenance](licenses/npm/safe-buffer-5.2.1.txt) |
| saxes | 6.0.0 | ISC | [Text and provenance](licenses/npm/saxes-6.0.0.txt) |
| scikit-learn | 1.6.1 | BSD-3-Clause | [Text and provenance](licenses/python/scikit-learn-1.6.1.txt) |
| scipy | 1.15.3 | BSD-3-Clause | [Text and provenance](licenses/python/scipy-1.15.3.txt) |
| semver | 7.8.5 | ISC | [Text and provenance](licenses/npm/semver-7.8.5.txt) |
| send | 1.2.1 | MIT | [Text and provenance](licenses/npm/send-1.2.1.txt) |
| serve-static | 2.2.1 | MIT | [Text and provenance](licenses/npm/serve-static-2.2.1.txt) |
| setprototypeof | 1.2.0 | ISC | [Text and provenance](licenses/npm/setprototypeof-1.2.0.txt) |
| shapely | 2.2.0 | BSD-3-Clause | [Text and provenance](licenses/python/shapely-2.2.0.txt) |
| shebang-command | 2.0.0 | MIT | [Text and provenance](licenses/npm/shebang-command-2.0.0.txt) |
| shebang-regex | 3.0.0 | MIT | [Text and provenance](licenses/npm/shebang-regex-3.0.0.txt) |
| signal-exit | 4.1.0 | ISC | [Text and provenance](licenses/npm/signal-exit-4.1.0.txt) |
| six | 1.17.0 | MIT | [Text and provenance](licenses/python/six-1.17.0.txt) |
| standardwebhooks | 1.1.1 | MIT | [Text and provenance](licenses/npm/standardwebhooks-1.1.1.txt) |
| statuses | 2.0.2 | MIT | [Text and provenance](licenses/npm/statuses-2.0.2.txt) |
| stax2-api | 4.2.2 | BSD-2-Clause | [Text and provenance](licenses/jar/stax2-api-4.2.2.txt) |
| strip-final-newline | 4.0.0 | MIT | [Text and provenance](licenses/npm/strip-final-newline-4.0.0.txt) |
| sympy | 1.13.1 | BSD-3-Clause | [Text and provenance](licenses/python/sympy-1.13.1.txt) |
| threadpoolctl | 3.7.0 | BSD-3-Clause | [Text and provenance](licenses/python/threadpoolctl-3.7.0.txt) |
| tiny-inflate | 1.0.3 | MIT | [Text and provenance](licenses/npm/tiny-inflate-1.0.3.txt) |
| toidentifier | 1.0.1 | MIT | [Text and provenance](licenses/npm/toidentifier-1.0.1.txt) |
| torch | 2.5.1+cpu | BSD-3-Clause | [Text and provenance](licenses/python/torch-2.5.1+cpu.txt) |
| ts-algebra | 2.0.0 | MIT | [Text and provenance](licenses/npm/ts-algebra-2.0.0.txt) |
| tslib | 2.8.1 | 0BSD | [Text and provenance](licenses/npm/tslib-2.8.1.txt) |
| turndown | 7.2.4 | MIT | [Text and provenance](licenses/npm/turndown-7.2.4.txt) |
| type-fest | 4.41.0 | MIT OR CC0-1.0 | [Text and provenance](licenses/npm/type-fest-4.41.0.txt) |
| typebox | 1.3.27 | MIT | [Text and provenance](licenses/npm/typebox-1.3.27.txt) |
| typing_extensions | 4.16.0 | PSF-2.0 | [Text and provenance](licenses/python/typing_extensions-4.16.0.txt) |
| undici | 8.11.2 | MIT | [Text and provenance](licenses/npm/undici-8.11.2.txt) |
| undici-types | 8.9.0 | MIT | [Text and provenance](licenses/npm/undici-types-8.9.0.txt) |
| unicode-properties | 1.4.1 | MIT | [Text and provenance](licenses/npm/unicode-properties-1.4.1.txt) |
| unicode-trie | 2.0.0 | MIT | [Text and provenance](licenses/npm/unicode-trie-2.0.0.txt) |
| unicorn-magic | 0.3.0 | MIT | [Text and provenance](licenses/npm/unicorn-magic-0.3.0.txt) |
| vary | 1.1.2 | MIT | [Text and provenance](licenses/npm/vary-1.1.2.txt) |
| web-streams-polyfill | 3.3.3 | MIT | [Text and provenance](licenses/npm/web-streams-polyfill-3.3.3.txt) |
| which | 2.0.2 | ISC | [Text and provenance](licenses/npm/which-2.0.2.txt) |
| which-command | 0.1.0 | MIT | [Text and provenance](licenses/npm/which-command-0.1.0.txt) |
| ws | 8.22.0 | MIT | [Text and provenance](licenses/npm/ws-8.22.0.txt) |
| wsl-utils | 1.0.1 | MIT | [Text and provenance](licenses/npm/wsl-utils-1.0.1.txt) |
| xmlchars | 2.2.0 | MIT | [Text and provenance](licenses/npm/xmlchars-2.2.0.txt) |
| xsdlib | 2022.7 | BSD-3-Clause | [Text and provenance](licenses/jar/xsdlib-2022.7.txt) |
| yaml | 2.9.1 | ISC | [Text and provenance](licenses/npm/yaml-2.9.1.txt) |
| yocto-queue | 1.2.2 | MIT | [Text and provenance](licenses/npm/yocto-queue-1.2.2.txt) |
| yoctocolors | 2.2.0 | MIT | [Text and provenance](licenses/npm/yoctocolors-2.2.0.txt) |
| zlib-ng | 2.3.3 | Zlib | [Text and provenance](licenses/native/sharp-zlib-ng-2.3.3.txt) |
| zod | 4.4.3 | MIT | [Text and provenance](licenses/npm/zod-4.4.3.txt) |
| zod | 4.6.7 | MIT | [Text and provenance](licenses/npm/zod-4.6.7.txt) |

## Apache-2.0 components

| Component | Version | License | Full license / attribution |
| --- | --- | --- | --- |
| @agentclientprotocol/sdk | 1.4.0 | Apache-2.0 | [Text and provenance](licenses/npm/agentclientprotocol-sdk-1.4.0.txt) |
| @aws-sdk/client-bedrock-runtime | 3.1127.0 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-client-bedrock-runtime-3.1127.0.txt) |
| @aws-sdk/core | 3.978.3 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-core-3.978.3.txt) |
| @aws-sdk/credential-provider-env | 3.972.74 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-credential-provider-env-3.972.74.txt) |
| @aws-sdk/credential-provider-http | 3.972.76 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-credential-provider-http-3.972.76.txt) |
| @aws-sdk/credential-provider-ini | 3.973.19 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-credential-provider-ini-3.973.19.txt) |
| @aws-sdk/credential-provider-login | 3.972.81 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-credential-provider-login-3.972.81.txt) |
| @aws-sdk/credential-provider-node | 3.972.86 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-credential-provider-node-3.972.86.txt) |
| @aws-sdk/credential-provider-process | 3.972.74 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-credential-provider-process-3.972.74.txt) |
| @aws-sdk/credential-provider-sso | 3.973.18 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-credential-provider-sso-3.973.18.txt) |
| @aws-sdk/credential-provider-web-identity | 3.972.80 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-credential-provider-web-identity-3.972.80.txt) |
| @aws-sdk/eventstream-handler-node | 3.972.36 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-eventstream-handler-node-3.972.36.txt) |
| @aws-sdk/middleware-eventstream | 3.972.31 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-middleware-eventstream-3.972.31.txt) |
| @aws-sdk/middleware-websocket | 3.972.56 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-middleware-websocket-3.972.56.txt) |
| @aws-sdk/nested-clients | 3.997.48 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-nested-clients-3.997.48.txt) |
| @aws-sdk/signature-v4-multi-region | 3.996.48 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-signature-v4-multi-region-3.996.48.txt) |
| @aws-sdk/token-providers | 3.1127.0 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-token-providers-3.1127.0.txt) |
| @aws-sdk/token-providers | 3.1150.0 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-token-providers-3.1150.0.txt) |
| @aws-sdk/types | 3.974.6 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-types-3.974.6.txt) |
| @aws-sdk/xml-builder | 3.972.41 | Apache-2.0 | [Text and provenance](licenses/npm/aws-sdk-xml-builder-3.972.41.txt) |
| @aws/lambda-invoke-store | 0.3.0 | Apache-2.0 | [Text and provenance](licenses/npm/aws-lambda-invoke-store-0.3.0.txt) |
| @google/genai | 2.21.0 | Apache-2.0 | [Text and provenance](licenses/npm/google-genai-2.21.0.txt) |
| @opentelemetry/api | 1.9.1 | Apache-2.0 | [Text and provenance](licenses/npm/opentelemetry-api-1.9.1.txt) |
| @opentelemetry/api-logs | 0.222.0 | Apache-2.0 | [Text and provenance](licenses/npm/opentelemetry-api-logs-0.222.0.txt) |
| @opentelemetry/core | 2.11.0 | Apache-2.0 | [Text and provenance](licenses/npm/opentelemetry-core-2.11.0.txt) |
| @opentelemetry/otlp-exporter-base | 0.222.0 | Apache-2.0 | [Text and provenance](licenses/npm/opentelemetry-otlp-exporter-base-0.222.0.txt) |
| @opentelemetry/otlp-transformer | 0.222.0 | Apache-2.0 | [Text and provenance](licenses/npm/opentelemetry-otlp-transformer-0.222.0.txt) |
| @opentelemetry/resources | 2.11.0 | Apache-2.0 | [Text and provenance](licenses/npm/opentelemetry-resources-2.11.0.txt) |
| @opentelemetry/sdk-logs | 0.222.0 | Apache-2.0 | [Text and provenance](licenses/npm/opentelemetry-sdk-logs-0.222.0.txt) |
| @opentelemetry/sdk-metrics | 2.11.0 | Apache-2.0 | [Text and provenance](licenses/npm/opentelemetry-sdk-metrics-2.11.0.txt) |
| @opentelemetry/sdk-trace | 2.11.0 | Apache-2.0 | [Text and provenance](licenses/npm/opentelemetry-sdk-trace-2.11.0.txt) |
| @opentelemetry/semantic-conventions | 1.43.0 | Apache-2.0 | [Text and provenance](licenses/npm/opentelemetry-semantic-conventions-1.43.0.txt) |
| @smithy/core | 3.36.0 | Apache-2.0 | [Text and provenance](licenses/npm/smithy-core-3.36.0.txt) |
| @smithy/credential-provider-imds | 4.5.2 | Apache-2.0 | [Text and provenance](licenses/npm/smithy-credential-provider-imds-4.5.2.txt) |
| @smithy/fetch-http-handler | 5.8.0 | Apache-2.0 | [Text and provenance](licenses/npm/smithy-fetch-http-handler-5.8.0.txt) |
| @smithy/node-http-handler | 4.12.1 | Apache-2.0 | [Text and provenance](licenses/npm/smithy-node-http-handler-4.12.1.txt) |
| @smithy/signature-v4 | 5.7.4 | Apache-2.0 | [Text and provenance](licenses/npm/smithy-signature-v4-5.7.4.txt) |
| @smithy/types | 4.19.0 | Apache-2.0 | [Text and provenance](licenses/npm/smithy-types-4.19.0.txt) |
| @swc/helpers | 0.5.23 | Apache-2.0 | [Text and provenance](licenses/npm/swc-helpers-0.5.23.txt) |
| commons-cli | 1.11.0 | Apache-2.0 | [Text and provenance](licenses/jar/commons-cli-1.11.0.txt) |
| commons-io | 2.21.0 | Apache-2.0 | [Text and provenance](licenses/jar/commons-io-2.21.0.txt) |
| detect-libc | 2.1.2 | Apache-2.0 | [Text and provenance](licenses/npm/detect-libc-2.1.2.txt) |
| ecdsa-sig-formatter | 1.0.11 | Apache-2.0 | [Text and provenance](licenses/npm/ecdsa-sig-formatter-1.0.11.txt) |
| flatbuffers | 25.12.19 | Apache-2.0 | [Text and provenance](licenses/python/flatbuffers-25.12.19.txt) |
| gaxios | 7.3.1 | Apache-2.0 | [Text and provenance](licenses/npm/gaxios-7.3.1.txt) |
| gcp-metadata | 8.1.2 | Apache-2.0 | [Text and provenance](licenses/npm/gcp-metadata-8.1.2.txt) |
| google-auth-library | 10.9.1 | Apache-2.0 | [Text and provenance](licenses/npm/google-auth-library-10.9.1.txt) |
| google-logging-utils | 1.1.3 | Apache-2.0 | [Text and provenance](licenses/npm/google-logging-utils-1.1.3.txt) |
| human-signals | 8.0.1 | Apache-2.0 | [Text and provenance](licenses/npm/human-signals-8.0.1.txt) |
| jsbi | 4.3.2 | Apache-2.0 | [Text and provenance](licenses/npm/jsbi-4.3.2.txt) |
| log4j-api | 2.25.3 | Apache-2.0 | [Text and provenance](licenses/jar/log4j-api-2.25.3.txt) |
| log4j-core | 2.25.3 | Apache-2.0 | [Text and provenance](licenses/jar/log4j-core-2.25.3.txt) |
| long | 5.3.2 | Apache-2.0 | [Text and provenance](licenses/npm/long-5.3.2.txt) |
| openai | 7.19.0 | Apache-2.0 | [Text and provenance](licenses/npm/openai-7.19.0.txt) |
| opencv-python | 5.0.0.93 | Apache-2.0 | [Text and provenance](licenses/python/opencv-python-5.0.0.93.txt) |
| packaging | 26.3 | Apache-2.0 OR BSD-2-Clause | [Text and provenance](licenses/python/packaging-26.3.txt) |
| packaging | 26.3 | Apache-2.0 OR BSD-2-Clause | [Text and provenance](licenses/python/packaging-26.3-2.txt) |
| pyarrow | 19.0.1 | Apache-2.0 | [Text and provenance](licenses/python/pyarrow-19.0.1.txt) |
| python-dateutil | 2.9.0.post0 | BSD-3-Clause OR Apache-2.0 | [Text and provenance](licenses/python/python-dateutil-2.9.0.post0.txt) |
| rapidocr-onnxruntime | 1.4.4 | Apache-2.0 | [Text and provenance](licenses/python/rapidocr-onnxruntime-1.4.4.txt) |
| sharp | 0.35.5 | Apache-2.0 | [Text and provenance](licenses/npm/sharp-0.35.5.txt) |
| sherpa-onnx-node | 1.13.8 | Apache-2.0 | [Text and provenance](licenses/npm/sherpa-onnx-node-1.13.8.txt) |
| sherpa-onnx-win-x64 | 1.13.8 | Apache-2.0 | [Text and provenance](licenses/npm/sherpa-onnx-win-x64-1.13.8.txt) |
| tzdata | 2026.5 | Apache-2.0 | [Text and provenance](licenses/python/tzdata-2026.5.txt) |
| woodstox-core | 7.1.1 | Apache-2.0 | [Text and provenance](licenses/jar/woodstox-core-7.1.1.txt) |

## Mozilla-licensed components

| Component | Version | License | Full license / attribution |
| --- | --- | --- | --- |
| @deepseek-ai/libreoffice-kit | 0.1.5 | MPL-2.0 | [Text and provenance](licenses/npm/deepseek-ai-libreoffice-kit-0.1.5.txt) |
| @deepseek-ai/libreoffice-kit-win32-x64 | 0.1.5 | MPL-2.0 | [Text and provenance](licenses/npm/deepseek-ai-libreoffice-kit-win32-x64-0.1.5.txt) |
| cairo | 1.18.6 | MPL-1.1 | [Text and provenance](licenses/native/sharp-cairo-1.18.6.txt) |
| LibreOffice Kit | 0.1.5 (@deepseek-ai/libreoffice-kit-win32-x64) | MPL-2.0 | [Text and provenance](licenses/native/libreoffice-kit.txt) |
| tqdm | 4.67.1 | MPL-2.0 AND MIT | [Text and provenance](licenses/python/tqdm-4.67.1.txt) |
| tqdm | 4.70.1 | MPL-2.0 AND MIT | [Text and provenance](licenses/python/tqdm-4.70.1.txt) |

## LGPL components

| Component | Version | License | Full license / attribution |
| --- | --- | --- | --- |
| @img/sharp-win32-x64 | 0.35.5 | Apache-2.0 AND LGPL-3.0-or-later | [Text and provenance](licenses/npm/img-sharp-win32-x64-0.35.5.txt) |
| FFmpeg (opencv-python build) | 7.1 (OpenCV 5.x binary recipe 06dc20cad65dc7fcf784f70c95d46750520889a7) | LGPL-2.1-or-later | [Text and provenance](licenses/native/ffmpeg.txt) |
| FriBidi | 1.0.17 | LGPL-2.1-or-later | [Text and provenance](licenses/native/sharp-fribidi-1.0.17.txt) |
| GLib | 2.90.0 | LGPL-2.1-or-later | [Text and provenance](licenses/native/sharp-glib-2.90.0.txt) |
| jna-inchi (native platform artifacts) | 1.3.1 | LGPL-2.1-or-later AND MIT | [Text and provenance](licenses/jar/jna-inchi-native-platform-artifacts-1.3.1.txt) |
| jna-inchi-api | 1.3.1 | LGPL-2.1-or-later | [Text and provenance](licenses/jar/jna-inchi-api-1.3.1.txt) |
| jna-inchi-core | 1.3.1 | LGPL-2.1-or-later | [Text and provenance](licenses/jar/jna-inchi-core-1.3.1.txt) |
| libexif | 0.6.26 | LGPL-2.1-or-later | [Text and provenance](licenses/native/sharp-libexif-0.6.26.txt) |
| libheif | 1.23.5 | LGPL-3.0-or-later | [Text and provenance](licenses/native/sharp-libheif-1.23.5.txt) |
| librsvg | 2.63.2 | LGPL-2.1-or-later | [Text and provenance](licenses/native/sharp-librsvg-2.63.2.txt) |
| libvips (via sharp) | libvips-42.dll via @img/sharp-win32-x64 0.35.5 | LGPL-3.0-or-later | [Text and provenance](licenses/native/libvips.txt) |
| Pango | 1.58.2 | LGPL-2.1-or-later | [Text and provenance](licenses/native/sharp-pango-1.58.2.txt) |
| proxy-libintl | 0.5 | LGPL-2.0-or-later | [Text and provenance](licenses/native/sharp-proxy-libintl-0.5.txt) |

## Java runtime with Classpath Exception

| Component | Version | License | Full license / attribution |
| --- | --- | --- | --- |
| Eclipse Temurin JDK (runtime image) | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-runtime-image-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.base | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.base-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.compiler | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.compiler-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.datatransfer | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.datatransfer-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.desktop | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.desktop-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.instrument | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.instrument-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.logging | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.logging-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.management | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.management-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.management.rmi | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.management.rmi-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.naming | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.naming-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.net.http | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.net.http-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.prefs | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.prefs-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.rmi | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.rmi-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.scripting | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.scripting-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.se | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.se-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.security.jgss | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.security.jgss-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.security.sasl | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.security.sasl-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.smartcardio | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.smartcardio-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.sql | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.sql-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.sql.rowset | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.sql.rowset-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.transaction.xa | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.transaction.xa-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.xml | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.xml-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module java.xml.crypto | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-java.xml.crypto-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.accessibility | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.accessibility-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.charsets | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.charsets-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.crypto.cryptoki | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.crypto.cryptoki-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.crypto.ec | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.crypto.ec-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.crypto.mscapi | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.crypto.mscapi-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.dynalink | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.dynalink-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.httpserver | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.httpserver-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.incubator.vector | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.incubator.vector-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.internal.vm.ci | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.internal.vm.ci-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.internal.vm.compiler | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.internal.vm.compiler-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.internal.vm.compiler.management | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.internal.vm.compiler.management-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.jdwp.agent | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.jdwp.agent-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.jfr | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.jfr-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.jsobject | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.jsobject-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.localedata | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.localedata-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.management | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.management-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.management.agent | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.management.agent-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.management.jfr | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.management.jfr-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.naming.dns | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.naming.dns-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.naming.rmi | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.naming.rmi-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.net | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.net-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.nio.mapmode | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.nio.mapmode-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.sctp | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.sctp-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.security.auth | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.security.auth-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.security.jgss | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.security.jgss-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.unsupported | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.unsupported-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.xml.dom | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.xml.dom-21.0.12.1+1-lts.txt) |
| Eclipse Temurin JDK module jdk.zipfs | 21.0.12.1+1-LTS | GPL-2.0-only WITH Classpath-exception-2.0 | [Text and provenance](licenses/java/eclipse-temurin-jdk-module-jdk.zipfs-21.0.12.1+1-lts.txt) |

## Other native components and proprietary redistributables

| Component | Version | License | Full license / attribution |
| --- | --- | --- | --- |
| @local/demo-mcp | 1.0.0 | MIT | [Text and provenance](licenses/npm/local-demo-mcp-1.0.0.txt) |
| @local/my-decoration | 1.0.0 | MIT | [Text and provenance](licenses/npm/local-my-decoration-1.0.0.txt) |
| bzip2 | bundled with CPython | bzip2-1.0.6 | [Text and provenance](licenses/native/bzip2.txt) |
| CSP5 | 0.3.1 | MIT | [Text and provenance](licenses/native/csp5.txt) |
| DeepSeek Harness desktop runtime | 0.2.1-rc.2 (@deepseek-ai/dsh-desktop-runtime, private) | LicenseRef-Per-Component-Licenses | [Text and provenance](licenses/native/deepseek-harness.txt) |
| Expat | 2.8.3 | MIT | [Text and provenance](licenses/native/expat.txt) |
| libffi | bundled with CPython | MIT | [Text and provenance](licenses/native/libffi.txt) |
| liblzma (XZ Utils) | bundled with CPython | LicenseRef-XZ-5.2.5-Public-Domain | [Text and provenance](licenses/native/liblzma.txt) |
| libmpdec | 2.5.1 | BSD-2-Clause | [Text and provenance](licenses/native/libmpdec.txt) |
| Microsoft Visual C++ Redistributable runtime | 14.40.33810.0 | NOASSERTION | [Text and provenance](licenses/native/msvc-runtime.txt) |
| Node.js | 24.21.0 | MIT | [Text and provenance](licenses/native/nodejs.txt) |
| OpenSSL | 3.5.8 | Apache-2.0 | [Text and provenance](licenses/native/openssl.txt) |
| OPSIN | 2.9.0 | MIT | [Text and provenance](licenses/native/opsin.txt) |
| PDFium | bundled via pypdfium2 5.14.0 | BSD-3-Clause | [Text and provenance](licenses/native/pdfium.txt) |
| SQLite | 3.53.1 | blessing | [Text and provenance](licenses/native/sqlite.txt) |
| Tcl/Tk | 8.6.12 | TCL | [Text and provenance](licenses/native/tcl-tk.txt) |
| tinyxml2 | statically linked, version not exposed | Zlib | [Text and provenance](licenses/native/tinyxml2.txt) |
| zlib | 1.3.2 | Zlib | [Text and provenance](licenses/native/zlib.txt) |

## Evidence and source availability

[License resolution record](licenses/resolution-20261030.json) records how the original 39 missing items were resolved. Example-template licenses are inherited from their actual containing package. Standard MIT terms supplied for metadata-only declarations are explicitly marked; no copyright year was invented.

Cairo is distributed by sharp-libvips under MPL-1.1. LGPL libraries retain the original license texts and the selected later-version terms used by the upstream prebuild. GNU GPL texts referenced by LGPLv3 are included under licenses/common/.

Original component-specific NOTICE files already embedded in npm directories and OPSIN JAR remain there. No upstream license is replaced by this inventory.

The source inventory is based on the distributed versions and build records; it does not claim that every third-party component was rebuilt during this audit.


## OCSR add-on (2026-10-30)

The literature-structure recognition add-on adds MolScribe 1.1.1 (MIT, code and
model card), its two MIT-licensed checkpoints, and an isolated Python 3.10 CPU
runtime. COMO (CC-BY-NC-4.0) is **not** bundled. Component versions, weight
SHA-256 values, source URLs and license texts are listed in licenses/notices/OCSR_NOTICES.md and
ocsr_runtime\LICENSES\. Recognition is local; no document or image is uploaded.


## CAS bilingual lookup

The standalone cas_zh_dict.sqlite contains Wikidata entries marked wikidata in the source catalog. Source: https://www.wikidata.org/ (CC0).
