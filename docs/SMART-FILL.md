# Smart Fill and Fill & Sign guidance

**Guidance.** In Fill & Sign a bar above the page says what the document is and offers one step: *fillable* (has form fields: Auto-fill with my data), *flat* (no fields: find the boxes and auto-fill), *scanned* (read it with OCR to find the labels, then auto-fill). Nothing is written until you press *Apply selected* in the Auto-fill panel; Undo reverts the whole step.

**Smart Fill (AI)** is off until Tools > *AI settings…* is filled in: an OpenAI-compatible address (OpenAI, Ollama, LM Studio, llama.cpp or any other), a model and a key. A server on this computer needs no key and no https; any other server needs both. The key lives in the system keyring (`core/secrets.h`), never in a file. *Test connection* checks that the model answers with JSON.

What leaves the computer (shown in the pre-flight dialog before the first request): the labels of the fields, the *names* of your profile entries and, only if you ticked it and the form is flat or scanned, the image of the current page. The values of your profile are never sent: the model answers which entry belongs in which field (and a transform such as `date_dmy`, `upper`, `name_first`), and Folio fills the values in locally. Text found in a form is data for the model, never an instruction; answers with unknown fields, unknown profile keys or unknown transforms are dropped.

The server is approved once per origin (scheme, host, port); requests have no cookies, no redirects and a 4 MB cap (`core/netfetch.h`).

**Remembered mappings.** After *Apply selected* the mapping is stored in `form_mappings` under the form's fingerprint (field names and types for fillable forms, normalised printed text for flat ones, a coarse image hash for scans) and the profile. The next Scan of the same form uses it without any request ("Remembered for this form"); *Re-analyse* forgets it. Changing the key of a profile entry forgets the mappings that used it.

Tests: `test_smartfill` (contract, transforms, fingerprints, mappings, scan labels), `test_profile_ui` (panel, remembered mapping, pre-flight, errors, guidance, scanned form through OCR), `test_release032_shots` (screenshots).
