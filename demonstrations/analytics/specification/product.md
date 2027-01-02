# G6 product specification · An editable analytical database

An analyst imports transactions, checks totals, changes a policy and
corrects individual sales while retaining an auditable link to every
original row. A C developer embeds the same workflow without a terminal.
All requirements below are mandatory for the future application. Current
deliverables are the [proof and reference package](record.md). Use the
[operation index](operations.md) for reverse traceability.

## One complete session

The following **planned** commands start from the exported project after
building. The program accepts a named report and typed parameters. The
library exposes the same operators for composing other queries. No general
SQL parser is required.

```sh
mesh-analytics demo
mesh-analytics load --schema sales --csv datasets/sales.csv --save sales.an
mesh-analytics run sales.an --report left-summary --backend both --csv ranked.csv --json run.json
mesh-analytics run sales.an --report tax --before-day 183 --tax-bp 875 --backend column
mesh-analytics edit sales.an --id 0 --set price=0.17 --save revised.an
mesh-analytics run revised.an --report tax --before-day 365 --tax-bp 0 --backend mesh
mesh-analytics compare --case retail320 --json retail.json
mesh-analytics replay --report retail.json
```

The first action is the small offline comparison in [verification](verification.md).
The sales report uses dimension keys 1, NULL, 1. For active 2025 rows
it returns −12 and 10 cents in order after HAVING. The whole join
contains nine rows with seven known amounts averaging 4/7 cent. The
unjoined active basis changes from 10 to −4 cents after editing ID zero.
Reload both files and compare ID four, which must still contain 0.03.
Never overwrite a source by default. Replay uses the recorded inputs,
operations and budgets, checks the full answer and creates fresh results.

Users may substitute another CSV with the same schema, supply a typed
dimension table, or use the retail, activity and scenario profiles in
[architecture](architecture.md). Include an example editing a query and
an input without recompiling. The retail report is equivalent to

```sql
SELECT region, category,
       SUM(qty * cents * (10000 - bps - :discount_bp)) AS net_numerator,
       SUM(qty * cents) AS gross_cents, COUNT(*) AS n
FROM sales WHERE day >= 0 AND day < 365
GROUP BY region, category ORDER BY region, category
```

Return net in 1/10,000 cents and average gross as gross_cents/n. Also
expose the second raw gross moment, tariff report, full grouped answer,
ordered settings and updated reports in [mathematics](mathematics.md).
The discount parameter defaults to zero. The tax report is a separate
gross calculation. No display rounding feeds a later calculation. When a typed result
feeds a predicate, DISTINCT, grouping, join or ORDER BY, use the exact
rational value under [M14](mathematics.md).
For example, 1/1 and 2/2 tie. Resolve equal primary keys by the
requested complete secondary order.

## Observable requirements

Unless stated otherwise the input is an open, valid snapshot, a typed
query and budgets. A successful call yields the specified complete answer.
All failures follow F23. Each short ID has prefix `AN-`.

| ID | User action | Required result and critical test |
| --- | --- | --- |
| F01 | Load CSV with a schema | Verify header, width, syntax and required fields before commit. Return accepted count. Identify first invalid record and field. |
| F02 | Inspect columns and supply parameters | Preserve signed integers, scale-two money, Boolean, day offset, categorical codes and nullable values. Reject incompatible units, excess digits and range violations. |
| F03 | Save, close and reopen | Recover schema, slots, deletions, current payloads, next ID and version. Truncation or unsupported version leaves the open database untouched. |
| F04 | Build a grouped store | Discover equality over all typed payload fields. Verify distinct support and exact weights. Keep the 1× result for unique data. |
| F05 | Retrieve or enumerate | Resolve stable IDs after edits, include deletion status on lookup, enumerate live rows in original insertion order, retain duplicates. |
| F06 | Filter | Compose comparisons, IS NULL, AND, OR and NOT. Keep only TRUE. Rebuild for a changed cutoff. |
| F07 | Project | Preserve requested columns and duplicates. Derive quantity × price, discounted net and taxed totals in exact units with null propagation. |
| F08 | Group | Support tuple keys including nullable keys, ungrouped and grouped empty inputs, 500 retail bins and optional 160-class evaluation. |
| F09 | Summarize | Return COUNT(*), COUNT(x), SUM, AVG, MIN and MAX with empty and all-null rules. Recover extrema after deleting the last minimum. |
| F10 | Deduplicate | DISTINCT includes one NULL if present. COUNT(DISTINCT x) ignores nulls. Removing one of two equal values leaves one distinct value. |
| F11 | Join | INNER, LEFT, SEMI and ANTI equijoins use SQL equality. Preserve duplicates, missing right tags and arbitrary output fanout within budget. |
| F12 | Examine variation | Report complete-case weighted means, population variances and covariance, including exact fractions, partition merges and zero mass. |
| F13 | Rank groups or records | HAVING precedes sorting. Provide ascending signed order, explicit null placement, complete tie breakers, LIMIT including zero and a cutoff inside a run. |
| F14 | Bind repeatedly | Reuse compatible plans and return every requested setting in order. Repeats remain visible. |
| F15 | Share expressions | Show the shared product, compiled coefficients, supporting fields, reuse count and any refusal. Never move a line-level truncation across a sum. |
| F16 | Insert, update or delete | Append new ID or change exactly one live ID. Split and merge groups. Reject unknown, deleted or exhausted IDs. |
| F17 | Refresh an observation | Maintain additive totals by signed contributions. Rebuild non-additive or invalidated results before exposing them. |
| F18 | Recover from invalidation | Reject a stale token and rebuild against the new snapshot, predicate, shape, order or budget. Recompile an incompatible Mesh plan and retry once. |
| F19 | Inspect a run | Report plan, actual routes, host work, timings, sizes, output, validation and failures per [protocol](verification.md). |
| F20 | Export | Emit ordered rows to CSV, exact typed values and observations to JSON. A failed write cannot publish a partial successful report. |
| F21 | Choose execution | Run row, column, Mesh and comparison modes. Provide the DuckDB experiment separately. Require equal answers before interpreting timing. |
| F22 | Assess scale | Quick, representative, structure loss, actual activity and bounded capacity runs return every attempted point or explicit refusal. |
| F23 | Handle failure | On invalid input, unsupported operation, overflow, budget, stale plan, allocation or I/O failure publish no answer or state change. Return status and diagnostic. Next valid request must work. |
| F24 | Integrate | Build in checkout, standalone and embedded. A C host executes two sessions and a failure without exiting, global state or application dependencies. |

## Five required extensions

| ID | Scope | Completion criterion |
| --- | --- | --- |
| A | Incremental analytics | Apply 10,000 specified corrections on Retail320. Validate 500 net values each time and every maintained field plus membership at the end. |
| B | Compile business scenarios | Run 256 discount settings, 1,000 price settings on the retail cohort and the exact small price model, tax and filter changes, four-point grid including a repeat and all option masks. |
| C | Factorized joins | Deliver four exact aggregates for a billion matching pairs and the region tariff join. Honor requests for actual pairs separately. Inspect all three alternative cohort routes. |
| D | Adaptive projections | Prove the tariff depends only on region and band. Use all 160 keys and validate every setting. Refine to full payload or ID when the query distinguishes members. |
| E | Sensitivities and inverse questions | Return the formal price tangent, verify the difference identity and solve exact affine targets. Refuse rounded or discrete derivatives, flat slopes and off-grid targets with reasons. |

Single-writer, local analytical sessions suffice. Distributed transactions,
collation of arbitrary text, floating-point SQL, general optimizers and
forecasts of consumer behavior are outside this scope. Category codes
are input data. A derivative describes a specified price rule at fixed
membership and demand. A changed eligibility decision needs a new query.
