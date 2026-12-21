-- SAMPLE DATA ONLY. Nothing here is a real venue, show or price.
-- Dates are relative to "now" (Kolkata time) so the shows are always upcoming.

INSERT INTO venues (id, name, address) VALUES
  (1, 'Sample Venue A (Main Hall)',  'Sample address, Kolkata'),
  (2, 'Sample Venue B (Studio)',     'Sample address, Kolkata'),
  (3, 'Sample Venue C (Open Stage)', 'Sample address, Kolkata');

INSERT INTO shows
  (title, title_bn, kind, venue_id, starts_at, duration_minutes, price_paise,
   capacity, tickets_sold, description, status, booking_mode, external_url)
VALUES
  ('Sample Play: The Lantern Seller', 'নমুনা নাটক: লণ্ঠনওয়ালা', 'play', 1,
   strftime('%Y-%m-%dT18:30', 'now', '+330 minutes', '+5 days'), 100, 30000, 120, 0,
   '[SAMPLE DATA] A placeholder description for a native-bookable play.',
   'published', 'native', NULL),
  ('Sample Play: Across the River', 'নমুনা নাটক: নদীর ওপারে', 'play', 2,
   strftime('%Y-%m-%dT19:00', 'now', '+330 minutes', '+9 days'), 90, 20000, 60, 0,
   '[SAMPLE DATA] A placeholder description for a native-bookable play.',
   'published', 'native', NULL),
  ('Sample Play: The Last Tram', 'নমুনা নাটক: শেষ ট্রাম', 'play', 1,
   strftime('%Y-%m-%dT18:00', 'now', '+330 minutes', '+14 days'), 110, 25000, 120, 0,
   '[SAMPLE DATA] A placeholder description for a native-bookable play.',
   'published', 'native', NULL),
  ('Sample Play: Market of Colours', 'নমুনা নাটক: রঙের হাট', 'play', 3,
   strftime('%Y-%m-%dT17:30', 'now', '+330 minutes', '+11 days'), 95, 35000, 200, 0,
   '[SAMPLE DATA] Externally managed show: tickets are sold on a partner site.',
   'published', 'external', 'https://example.com/sample-partner-tickets'),
  ('Sample Event: Poetry Evening', 'নমুনা অনুষ্ঠান: কবিতা সন্ধ্যা', 'event', 2,
   strftime('%Y-%m-%dT18:00', 'now', '+330 minutes', '+7 days'), 75, 10000, 40, 0,
   '[SAMPLE DATA] A placeholder description for a native-bookable event.',
   'published', 'native', NULL),
  ('Sample Event: Theatre Workshop', 'নমুনা অনুষ্ঠান: নাট্য কর্মশালা', 'event', 3,
   strftime('%Y-%m-%dT11:00', 'now', '+330 minutes', '+20 days'), 180, 0, 30, 0,
   '[SAMPLE DATA] Not bookable online: no booking button is shown.',
   'published', 'none', NULL),
  ('Sample Play: Song of Dawn', 'নমুনা নাটক: ভোরের গান', 'play', 2,
   strftime('%Y-%m-%dT19:30', 'now', '+330 minutes', '+3 days'), 80, 15000, 20, 18,
   '[SAMPLE DATA] Nearly sold out, to demonstrate the seat limit.',
   'published', 'native', NULL),
  ('Sample Event: Folk Music Night', 'নমুনা অনুষ্ঠান: লোকসঙ্গীত সন্ধ্যা', 'event', 3,
   strftime('%Y-%m-%dT18:30', 'now', '+330 minutes', '+30 days'), 120, 12000, 80, 0,
   '[SAMPLE DATA] Hidden draft: visible to admins only.',
   'hidden', 'native', NULL);
