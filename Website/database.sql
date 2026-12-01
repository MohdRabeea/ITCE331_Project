-- Only needed if you want to rebuild the database from scratch (drops the old one).
DROP DATABASE IF EXISTS delivery_robot;
CREATE DATABASE delivery_robot CHARACTER SET utf8mb4;
USE delivery_robot;

CREATE TABLE users (
  id INT AUTO_INCREMENT PRIMARY KEY,
  username VARCHAR(50) NOT NULL UNIQUE,
  password VARCHAR(100) NOT NULL,
  role ENUM('admin','sender') NOT NULL,
  failed_attempts INT NOT NULL DEFAULT 0,
  locked_until DATETIME NULL
);
CREATE TABLE receivers (
  id INT AUTO_INCREMENT PRIMARY KEY,
  room VARCHAR(10) NOT NULL UNIQUE,
  guest_name VARCHAR(80) NULL,
  pin CHAR(4) NOT NULL UNIQUE
);
CREATE TABLE queue (
  id INT AUTO_INCREMENT PRIMARY KEY,
  room VARCHAR(10) NOT NULL,
  item_description VARCHAR(200) NOT NULL,
  status ENUM('Pending','In transit','Delivered','Cancelled','Failed') NOT NULL DEFAULT 'Pending',
  created_by INT NULL,
  created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE alerts (
  id INT AUTO_INCREMENT PRIMARY KEY,
  code VARCHAR(30) NOT NULL,
  detail VARCHAR(200) NULL,
  is_read TINYINT(1) NOT NULL DEFAULT 0,
  created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE event_log (
  id INT AUTO_INCREMENT PRIMARY KEY,
  message VARCHAR(200) NOT NULL,
  created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE robot_status (
  id INT PRIMARY KEY DEFAULT 1,
  state VARCHAR(20) NOT NULL DEFAULT 'OFFLINE',
  room VARCHAR(10) NULL,
  last_junction INT NULL,
  battery INT NULL,
  locked TINYINT(1) NULL,
  item TINYINT(1) NULL,
  obstacle TINYINT(1) NULL,
  updated_at DATETIME NULL
);
INSERT INTO robot_status (id) VALUES (1);
INSERT INTO users (username, password, role) VALUES ('admin','admin123','admin'),('sender1','sender123','sender');
INSERT INTO receivers (room, guest_name, pin) VALUES ('A','Test Guest A','1111'),('B','Test Guest B','2222'),('C','Test Guest C','3333');
