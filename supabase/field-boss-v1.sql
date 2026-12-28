-- Field Boss: one row per person per workday, in plain columns so Field Twin can read them. Already applied to the shared project.
create table if not exists public.autonomous_boss_days (
  user_id uuid not null default auth.uid() references auth.users(id) on delete cascade,
  day date not null,
  calls integer check (calls between 0 and 40),
  site_hours numeric check (site_hours between 0 and 24),
  drive_hours numeric check (drive_hours between 0 and 24),
  paid_hours numeric check (paid_hours between 0 and 24),
  miles numeric check (miles between 0 and 1500),
  miles_in boolean, hours_in boolean, off boolean,
  think text check (length(think) <= 600),
  guess integer check (guess between 0 and 200),
  updated_at timestamptz not null default now(),
  primary key (user_id, day)
);
-- Everything else the boss keeps: jobs, log, rules, business orders.
create table if not exists public.autonomous_boss_state (
  user_id uuid not null default auth.uid() references auth.users(id) on delete cascade,
  key text not null check (length(key) <= 80),
  data jsonb not null check (octet_length(data::text) < 262144),
  updated_at timestamptz not null default now(),
  primary key (user_id, key)
);
alter table public.autonomous_boss_days enable row level security;
alter table public.autonomous_boss_state enable row level security;
drop policy if exists autonomous_boss_days_own on public.autonomous_boss_days;
create policy autonomous_boss_days_own on public.autonomous_boss_days for all to authenticated using (user_id = (select auth.uid())) with check (user_id = (select auth.uid()));
drop policy if exists autonomous_boss_state_own on public.autonomous_boss_state;
create policy autonomous_boss_state_own on public.autonomous_boss_state for all to authenticated using (user_id = (select auth.uid())) with check (user_id = (select auth.uid()));
revoke all on public.autonomous_boss_days, public.autonomous_boss_state from anon;
grant select, insert, update, delete on public.autonomous_boss_days, public.autonomous_boss_state to authenticated;
notify pgrst, 'reload schema';
