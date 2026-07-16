-- Telemetry persistence layer — triggers
--
-- One trigger: devices.first_seen_at / last_seen_at are denormalized state,
-- kept correct as frames land, instead of a SELECT MAX(received_at) at
-- query time on every dashboard/query hit.

CREATE OR REPLACE FUNCTION on_frame_insert() RETURNS TRIGGER AS $$
BEGIN
    UPDATE devices
    SET first_seen_at = COALESCE(first_seen_at, NEW.received_at),
        last_seen_at = GREATEST(COALESCE(last_seen_at, NEW.received_at), NEW.received_at)
    WHERE id = NEW.device_id;
    RETURN NEW;
END;
$$ LANGUAGE plpgsql;

CREATE TRIGGER trg_frame_touches_device
    AFTER INSERT ON frames
    FOR EACH ROW
    EXECUTE FUNCTION on_frame_insert();
